#include "Terrain.h"

#include <algorithm>
#include <cmath>

#include "Scene.h"

namespace TNgine::Terrain
{
	namespace
	{
		uint32 Resolution(const TerrainComponent& terrain) { return std::max(terrain.Resolution, 2u); }

		float Raw(const TerrainComponent& terrain, int x, int z)
		{
			const int r = static_cast<int>(Resolution(terrain));
			x = std::clamp(x, 0, r - 1);
			z = std::clamp(z, 0, r - 1);
			const size_t i = static_cast<size_t>(z) * static_cast<size_t>(r) + static_cast<size_t>(x);
			return i < terrain.Heights.size() ? terrain.Heights[i] : 0.0f;
		}
	}

	void EnsureHeights(TerrainComponent& terrain)
	{
		terrain.Resolution = std::clamp(terrain.Resolution, 2u, 1025u);
		const size_t count = static_cast<size_t>(terrain.Resolution) * terrain.Resolution;
		if (terrain.Heights.size() != count) terrain.Heights.assign(count, 0.0f);
		if (!terrain.Paint.empty() && terrain.Paint.size() != count) terrain.Paint.clear();
	}

	void Resize(TerrainComponent& terrain, uint32 resolution)
	{
		resolution = std::clamp(resolution, 2u, 1025u);
		if (resolution == terrain.Resolution && terrain.Heights.size() == size_t(resolution) * resolution) return;
		const TerrainComponent old = terrain;
		const size_t oldResolution = Resolution(old);
		const bool had = old.Heights.size() == oldResolution * oldResolution;
		const bool painted = had && old.Paint.size() == old.Heights.size();
		terrain.Paint.assign(painted ? size_t(resolution) * resolution : 0, glm::vec4(0.0f));
		terrain.PaintRow0 = 0;
		terrain.PaintRow1 = 1 << 30;
		auto paintAt = [&](int x, int z) { return old.Paint[size_t(std::min<int>(z, int(oldResolution) - 1)) * oldResolution + size_t(std::min<int>(x, int(oldResolution) - 1))]; };
		terrain.Resolution = resolution;
		terrain.Heights.assign(size_t(resolution) * resolution, 0.0f);
		if (had)
		{
			const float scale = float(Resolution(old) - 1) / float(resolution - 1);
			for (uint32 z = 0; z < resolution; ++z)
			{
				for (uint32 x = 0; x < resolution; ++x)
				{
					// Bilinear in the old grid.
					const float fx = float(x) * scale, fz = float(z) * scale;
					const int x0 = int(fx), z0 = int(fz);
					const float tx = fx - float(x0), tz = fz - float(z0);
					const float h = (Raw(old, x0, z0) * (1.0f - tx) + Raw(old, x0 + 1, z0) * tx) * (1.0f - tz) +
						(Raw(old, x0, z0 + 1) * (1.0f - tx) + Raw(old, x0 + 1, z0 + 1) * tx) * tz;
					terrain.Heights[size_t(z) * resolution + x] = h;
					if (painted) terrain.Paint[size_t(z) * resolution + x] = glm::mix(glm::mix(paintAt(x0, z0), paintAt(x0 + 1, z0), tx), glm::mix(paintAt(x0, z0 + 1), paintAt(x0 + 1, z0 + 1), tx), tz);
				}
			}
		}
		++terrain.Version;
	}

	float Spacing(const TerrainComponent& terrain)
	{
		return std::max(terrain.Size, 0.01f) / float(Resolution(terrain) - 1);
	}

	float HeightAt(const TerrainComponent& terrain, int x, int z)
	{
		return Raw(terrain, x, z) * terrain.Height;
	}

	bool Sample(const TerrainComponent& terrain, float x, float z, float& height, glm::vec3& normal)
	{
		const float half = std::max(terrain.Size, 0.01f) * 0.5f;
		if (x < -half || x > half || z < -half || z > half) return false;
		const float spacing = Spacing(terrain);
		const int last = static_cast<int>(Resolution(terrain)) - 2;
		const float gx = (x + half) / spacing, gz = (z + half) / spacing;
		const int cx = std::clamp(static_cast<int>(gx), 0, last), cz = std::clamp(static_cast<int>(gz), 0, last);
		const float fx = std::clamp(gx - float(cx), 0.0f, 1.0f), fz = std::clamp(gz - float(cz), 0.0f, 1.0f);
		const float h00 = HeightAt(terrain, cx, cz), h10 = HeightAt(terrain, cx + 1, cz);
		const float h01 = HeightAt(terrain, cx, cz + 1), h11 = HeightAt(terrain, cx + 1, cz + 1);
		// The cell's two triangles, split along its +X+Z diagonal (as the mesh).
		if (fz >= fx)
		{
			height = h00 + fz * (h01 - h00) + fx * (h11 - h01);
			normal = glm::normalize(glm::vec3(-(h11 - h01), spacing, -(h01 - h00)));
		}
		else
		{
			height = h00 + fx * (h10 - h00) + fz * (h11 - h10);
			normal = glm::normalize(glm::vec3(-(h10 - h00), spacing, -(h11 - h10)));
		}
		return true;
	}

	bool Raycast(const TerrainComponent& terrain, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
	{
		// Clip the ray to the terrain's box, then march in steps of half a cell; the first step that
		// goes below the surface is refined by bisection.
		const float half = std::max(terrain.Size, 0.01f) * 0.5f;
		const glm::vec3 lo(-half, std::min(terrain.Height, 0.0f) - 0.01f, -half), hi(half, std::max(terrain.Height, 0.0f) + 0.01f, half);   // heights are 0..1
		float enter = 0.0f, leave = maxDistance;
		for (int a = 0; a < 3; ++a)
		{
			if (std::abs(direction[a]) < 1e-9f)
			{
				if (origin[a] < lo[a] || origin[a] > hi[a]) return false;
				continue;
			}
			float t0 = (lo[a] - origin[a]) / direction[a], t1 = (hi[a] - origin[a]) / direction[a];
			if (t0 > t1) std::swap(t0, t1);
			enter = std::max(enter, t0);
			leave = std::min(leave, t1);
		}
		if (enter > leave) return false;

		auto above = [&](float t, float& gap)
		{
			const glm::vec3 p = origin + direction * t;
			float h;
			glm::vec3 n;
			if (!Sample(terrain, std::clamp(p.x, -half, half), std::clamp(p.z, -half, half), h, n)) { gap = 1.0f; return true; }
			gap = p.y - h;
			return gap >= 0.0f;
		};
		const float step = Spacing(terrain) * 0.5f;
		float gap = 0.0f;
		if (!above(enter, gap))
		{
			if (enter > 0.0f) { distance = enter; float h; Sample(terrain, std::clamp(origin.x + direction.x * enter, -half, half), std::clamp(origin.z + direction.z * enter, -half, half), h, normal); return true; }
			return false;   // starts under the ground: no hit (like a ray from inside a box)
		}
		float previous = enter;
		for (float t = enter + step; ; t += step)
		{
			const float at = std::min(t, leave);
			if (!above(at, gap))
			{
				float a = previous, b = at;
				for (int i = 0; i < 20; ++i)
				{
					const float m = 0.5f * (a + b);
					if (above(m, gap)) a = m; else b = m;
				}
				distance = b;
				const glm::vec3 p = origin + direction * b;
				float h;
				Sample(terrain, std::clamp(p.x, -half, half), std::clamp(p.z, -half, half), h, normal);
				return true;
			}
			previous = at;
			if (at >= leave) return false;
		}
	}

	namespace
	{
		// The vertices of rows [row0, row1] (all columns), appended.
		void BuildRows(const TerrainComponent& terrain, uint32 row0, uint32 row1, std::vector<MeshVertex>& out)
		{
			const uint32 r = Resolution(terrain);
			const float spacing = Spacing(terrain);
			const float half = std::max(terrain.Size, 0.01f) * 0.5f;
			const float tiling = std::max(terrain.TextureTiling, 0.01f);
			for (uint32 z = row0; z <= row1 && z < r; ++z)
			{
				for (uint32 x = 0; x < r; ++x)
				{
					const int ix = int(x), iz = int(z);
					// Smooth normal from the neighbours (central differences).
					const float dx = HeightAt(terrain, ix + 1, iz) - HeightAt(terrain, ix - 1, iz);
					const float dz = HeightAt(terrain, ix, iz + 1) - HeightAt(terrain, ix, iz - 1);
					const glm::vec3 position(-half + float(x) * spacing, HeightAt(terrain, ix, iz), -half + float(z) * spacing);
					const glm::vec3 normal = glm::normalize(glm::vec3(-dx, 2.0f * spacing, -dz));
					out.push_back({ position, normal, glm::vec2(position.x, position.z) / tiling });
				}
			}
		}

		// The painted weights as an RGBA8 texture, one texel per vertex; only the rows painted since.
		void UpdatePaintMap(TerrainComponent& terrain, RHIDevice& device)
		{
			const uint32 r = Resolution(terrain);
			if (terrain.Layers.empty() || terrain.Paint.size() != size_t(r) * r)
			{
				terrain.PaintMap.reset();
				return;
			}
			if (!terrain.PaintMap || terrain.PaintMap->GetWidth() != r)
			{
				TextureDesc desc;
				desc.Width = desc.Height = r;
				desc.Format = RHIFormat::RGBA8_UNORM;
				desc.Usage = TextureUsage::Sampled;
				desc.DebugName = "Terrain Paint";
				terrain.PaintMap = device.CreateTexture(desc);
				terrain.PaintRow0 = 0;
				terrain.PaintRow1 = 1 << 30;
				if (!terrain.PaintMap) return;
			}
			if (terrain.PaintRow0 > terrain.PaintRow1) return;
			const uint32 row0 = uint32(std::max(terrain.PaintRow0, 0)), row1 = std::min(uint32(terrain.PaintRow1), r - 1);
			std::vector<glm::u8vec4> texels;
			texels.reserve(size_t(row1 - row0 + 1) * r);
			for (size_t i = size_t(row0) * r; i < size_t(row1 + 1) * r; ++i)
			{
				texels.emplace_back(glm::clamp(terrain.Paint[i], 0.0f, 1.0f) * 255.0f + 0.5f);
			}
			TextureRegion region;
			region.Y = row0;
			region.Width = r;
			region.Height = row1 - row0 + 1;
			device.UploadTexture(terrain.PaintMap.get(), texels.data(), region);
			terrain.PaintRow0 = 1;
			terrain.PaintRow1 = 0;
		}

		void MarkPainted(TerrainComponent& terrain, int row0, int row1)
		{
			const bool none = terrain.PaintRow0 > terrain.PaintRow1;
			++terrain.PaintVersion;
			terrain.PaintRow0 = none ? row0 : std::min(terrain.PaintRow0, row0);
			terrain.PaintRow1 = none ? row1 : std::max(terrain.PaintRow1, row1);
		}

		glm::vec4 ShapeKey(const TerrainComponent& terrain)
		{
			return { terrain.Size, float(Resolution(terrain)), terrain.Height, terrain.TextureTiling };
		}
	}

	MeshData BuildMesh(const TerrainComponent& terrain)
	{
		MeshData data;
		const uint32 r = Resolution(terrain);
		data.Vertices.reserve(size_t(r) * r);
		BuildRows(terrain, 0, r - 1, data.Vertices);
		data.Indices.reserve(size_t(r - 1) * (r - 1) * 6);
		for (uint32 z = 0; z + 1 < r; ++z)
		{
			for (uint32 x = 0; x + 1 < r; ++x)
			{
				const uint32 i0 = z * r + x, i1 = i0 + 1, i2 = i0 + r, i3 = i2 + 1;
				data.Indices.insert(data.Indices.end(), { i0, i2, i3, i0, i3, i1 });   // counter-clockwise from above
			}
		}
		return data;
	}

	void UpdateMeshes(Scene& scene, RHIDevice* device)
	{
		for (auto [handle, terrain] : scene.View<TerrainComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (device) UpdatePaintMap(terrain, *device);
			auto* renderer = entity.TryGetComponent<MeshRendererComponent>();
			if (!renderer) continue;
			// Up to date, unless its mesh was swapped for another one (the inspector's mesh buttons).
			const bool own = renderer->MeshAsset && renderer->MeshAsset->GetName() == "Terrain" && (!device || renderer->MeshAsset->IsValid());
			if (terrain.BuiltVersion == terrain.Version && own) continue;
			EnsureHeights(terrain);

			// Only sculpted (same shape, rows known): just those rows, into the mesh's updatable vertices.
			const uint32 r = Resolution(terrain);
			if (own && terrain.DirtyRow0 >= 0 && terrain.BuiltShape == ShapeKey(terrain) && renderer->MeshAsset->GetVertexCount() == size_t(r) * r)
			{
				const uint32 row0 = uint32(std::max(terrain.DirtyRow0, 0)), row1 = std::min(uint32(terrain.DirtyRow1), r - 1);
				std::vector<MeshVertex> rows;
				rows.reserve(size_t(row1 - row0 + 1) * r);
				BuildRows(terrain, row0, row1, rows);
				renderer->MeshAsset->UpdateVertices(row0 * r, rows);
			}
			else
			{
				const MeshData data = BuildMesh(terrain);
				renderer->MeshAsset = device ? std::make_shared<Mesh>(*device, data.Vertices, data.Indices, "Terrain", false)
					: std::make_shared<Mesh>(data.Vertices, data.Indices, "Terrain", false);
				if (device) renderer->MeshAsset->EnableVertexUpdates(*device);
			}
			terrain.BuiltVersion = terrain.Version;
			terrain.BuiltShape = ShapeKey(terrain);
			terrain.DirtyRow0 = terrain.DirtyRow1 = -1;
		}
	}

	void Paint(TerrainComponent& terrain, const glm::vec2& center, float radius, float strength, int layer, float dt)
	{
		if (layer >= static_cast<int>(std::min(terrain.Layers.size(), TerrainComponent::MaxLayers))) return;
		EnsureHeights(terrain);
		if (terrain.Paint.empty())
		{
			if (layer < 0) return;   // nothing to erase
			terrain.Paint.assign(terrain.Heights.size(), glm::vec4(0.0f));
		}
		radius = std::max(radius, 0.01f);
		const int r = static_cast<int>(terrain.Resolution);
		const float spacing = Spacing(terrain);
		const float half = std::max(terrain.Size, 0.01f) * 0.5f;
		const int x0 = std::max(0, int(std::floor((center.x - radius + half) / spacing)));
		const int x1 = std::min(r - 1, int(std::ceil((center.x + radius + half) / spacing)));
		const int z0 = std::max(0, int(std::floor((center.y - radius + half) / spacing)));
		const int z1 = std::min(r - 1, int(std::ceil((center.y + radius + half) / spacing)));
		if (x0 > x1 || z0 > z1) return;
		for (int z = z0; z <= z1; ++z)
		{
			for (int x = x0; x <= x1; ++x)
			{
				const glm::vec2 p(-half + float(x) * spacing, -half + float(z) * spacing);
				const float d = glm::length(p - center) / radius;
				if (d >= 1.0f) continue;
				const float falloff = std::min(1.0f, 2.0f * (1.0f - d));   // full in the middle half
				const float share = std::min(strength * dt * falloff, 1.0f);
				glm::vec4& w = terrain.Paint[size_t(z) * size_t(r) + size_t(x)];
				w *= 1.0f - share;
				if (layer >= 0) w[layer] += share;
			}
		}
		MarkPainted(terrain, z0, z1);
	}

	void PaintSlopes(TerrainComponent& terrain, int layer, float fromDegrees, float blendDegrees)
	{
		if (layer < 0 || layer >= static_cast<int>(std::min(terrain.Layers.size(), TerrainComponent::MaxLayers))) return;
		EnsureHeights(terrain);
		if (terrain.Paint.empty()) terrain.Paint.assign(terrain.Heights.size(), glm::vec4(0.0f));
		const int r = static_cast<int>(terrain.Resolution);
		const float spacing = Spacing(terrain);
		for (int z = 0; z < r; ++z)
		{
			for (int x = 0; x < r; ++x)
			{
				const float dx = HeightAt(terrain, x + 1, z) - HeightAt(terrain, x - 1, z);
				const float dz = HeightAt(terrain, x, z + 1) - HeightAt(terrain, x, z - 1);
				// (one-sided on the border: the clamped neighbour is the vertex itself)
				const float runX = spacing * float(std::min(x + 1, r - 1) - std::max(x - 1, 0));
				const float runZ = spacing * float(std::min(z + 1, r - 1) - std::max(z - 1, 0));
				const float degrees = glm::degrees(std::atan(glm::length(glm::vec2(dx / runX, dz / runZ))));
				const float share = glm::smoothstep(0.0f, 1.0f, (degrees - fromDegrees) / std::max(blendDegrees, 0.01f));
				if (share <= 0.0f) continue;
				glm::vec4& w = terrain.Paint[size_t(z) * size_t(r) + size_t(x)];
				w *= 1.0f - share;
				w[layer] += share;
			}
		}
		MarkPainted(terrain, 0, r - 1);
	}

	void RemoveLayer(TerrainComponent& terrain, size_t layer)
	{
		if (layer >= terrain.Layers.size()) return;
		terrain.Layers.erase(terrain.Layers.begin() + static_cast<std::ptrdiff_t>(layer));
		for (glm::vec4& w : terrain.Paint)
		{
			for (int i = static_cast<int>(layer); i < 3; ++i) w[i] = w[i + 1];
			w[3] = 0.0f;
		}
		if (terrain.Layers.empty()) terrain.Paint.clear();
		MarkPainted(terrain, 0, 1 << 30);
	}

	int LayerAt(const TerrainComponent& terrain, float x, float z)
	{
		const int r = static_cast<int>(Resolution(terrain));
		const float half = std::max(terrain.Size, 0.01f) * 0.5f;
		if (terrain.Paint.size() != size_t(r) * size_t(r) || std::abs(x) > half || std::abs(z) > half) return -1;
		const int cx = std::clamp(static_cast<int>(std::lround((x + half) / Spacing(terrain))), 0, r - 1);
		const int cz = std::clamp(static_cast<int>(std::lround((z + half) / Spacing(terrain))), 0, r - 1);
		const glm::vec4& w = terrain.Paint[size_t(cz) * size_t(r) + size_t(cx)];
		int best = -1;
		float most = 1.0f - (w.x + w.y + w.z + w.w);   // the base
		for (int i = 0; i < static_cast<int>(std::min(terrain.Layers.size(), TerrainComponent::MaxLayers)); ++i)
		{
			if (w[i] > most) { most = w[i]; best = i; }
		}
		return best;
	}

	void Sculpt(TerrainComponent& terrain, const glm::vec2& center, float radius, float strength, Brush brush, float dt, float flattenTo)
	{
		EnsureHeights(terrain);
		radius = std::max(radius, 0.01f);
		const int r = static_cast<int>(terrain.Resolution);
		const float spacing = Spacing(terrain);
		const float half = std::max(terrain.Size, 0.01f) * 0.5f;
		const float heightScale = std::max(terrain.Height, 0.001f);
		const int x0 = std::max(0, int(std::floor((center.x - radius + half) / spacing)));
		const int x1 = std::min(r - 1, int(std::ceil((center.x + radius + half) / spacing)));
		const int z0 = std::max(0, int(std::floor((center.y - radius + half) / spacing)));
		const int z1 = std::min(r - 1, int(std::ceil((center.y + radius + half) / spacing)));
		if (x0 > x1 || z0 > z1) return;

		const std::vector<float> before = terrain.Heights;   // smoothing reads the old values
		for (int z = z0; z <= z1; ++z)
		{
			for (int x = x0; x <= x1; ++x)
			{
				const glm::vec2 p(-half + float(x) * spacing, -half + float(z) * spacing);
				const float d = glm::length(p - center) / radius;
				if (d >= 1.0f) continue;
				const float falloff = 0.5f + 0.5f * std::cos(d * 3.14159265f);   // soft edge
				float& h = terrain.Heights[size_t(z) * size_t(r) + size_t(x)];
				switch (brush)
				{
				case Brush::Raise: h += strength * dt * falloff / heightScale; break;
				case Brush::Lower: h -= strength * dt * falloff / heightScale; break;
				case Brush::Smooth:
				{
					float sum = 0.0f;
					int count = 0;
					for (int oz = -1; oz <= 1; ++oz)
					{
						for (int ox = -1; ox <= 1; ++ox)
						{
							const int nx = std::clamp(x + ox, 0, r - 1), nz = std::clamp(z + oz, 0, r - 1);
							sum += before[size_t(nz) * size_t(r) + size_t(nx)];
							++count;
						}
					}
					h += (sum / float(count) - h) * std::min(strength * dt * falloff, 1.0f);
					break;
				}
				case Brush::Flatten:
					h += (flattenTo / heightScale - h) * std::min(strength * dt * falloff, 1.0f);
					break;
				}
				h = std::clamp(h, 0.0f, 1.0f);
			}
		}
		// The mesh only rebuilds these rows (and their neighbours, whose normals changed).
		const int row0 = std::max(z0 - 1, 0), row1 = std::min(z1 + 1, r - 1);
		terrain.DirtyRow0 = terrain.DirtyRow0 < 0 ? row0 : std::min(terrain.DirtyRow0, row0);
		terrain.DirtyRow1 = std::max(terrain.DirtyRow1, row1);
		++terrain.Version;
	}
}
