#include "Foliage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Terrain.h"

namespace TNgine::Foliage
{
	namespace
	{
		// The same random numbers for the same cell, whatever happens elsewhere on the terrain.
		struct CellRandom
		{
			uint32 State;
			CellRandom(uint32 x, uint32 z, uint32 seed) : State((x * 73856093u) ^ (z * 19349663u) ^ (seed * 83492791u) ^ 0x9E3779B9u)
			{
				if (State == 0) State = 1;
				for (int i = 0; i < 4; ++i) Next();
			}
			float Next()
			{
				State ^= State << 13;
				State ^= State >> 17;
				State ^= State << 5;
				return static_cast<float>(State >> 8) / 16777216.0f;
			}
		};

		// How much of the ground there is the wanted layer (0..1).
		float Coverage(const TerrainComponent& terrain, int layer, float x, float z)
		{
			if (layer == FoliageComponent::AnyGround) return 1.0f;
			const int r = static_cast<int>(std::max(terrain.Resolution, 2u));
			if (terrain.Paint.size() != static_cast<size_t>(r) * static_cast<size_t>(r)) return layer == FoliageComponent::BaseGround ? 1.0f : 0.0f;
			const float half = terrain.Size * 0.5f, spacing = Terrain::Spacing(terrain);
			const int cx = std::clamp(static_cast<int>(std::lround((x + half) / spacing)), 0, r - 1);
			const int cz = std::clamp(static_cast<int>(std::lround((z + half) / spacing)), 0, r - 1);
			const glm::vec4& w = terrain.Paint[static_cast<size_t>(cz) * static_cast<size_t>(r) + static_cast<size_t>(cx)];
			return layer == FoliageComponent::BaseGround ? 1.0f - (w.x + w.y + w.z + w.w) : layer < 4 ? w[layer] : 0.0f;
		}
	}

	Result Generate(const TerrainComponent& terrain, const FoliageComponent::Type& type)
	{
		Result result;
		if (type.Density <= 0.0f || terrain.Size <= 0.0f) return result;
		// One try per cell, anywhere in it: random looking, without clumps or a visible grid.
		float cell = std::sqrt(100.0f / type.Density);
		cell = std::max(cell, terrain.Size / std::sqrt(static_cast<float>(kMaxInstances)));
		const float half = terrain.Size * 0.5f;
		const float minUp = std::cos(glm::radians(std::clamp(type.MaxSlope, 0.0f, 90.0f)));
		const int tiles = std::max(1, static_cast<int>(std::ceil(terrain.Size / kChunkSize)));
		const int cells = std::max(1, static_cast<int>(std::ceil(terrain.Size / cell)));

		std::vector<std::vector<Instance>> byTile(static_cast<size_t>(tiles) * static_cast<size_t>(tiles));
		for (int cz = 0; cz < cells; ++cz)
		{
			for (int cx = 0; cx < cells; ++cx)
			{
				CellRandom random(static_cast<uint32>(cx), static_cast<uint32>(cz), type.Seed);
				const float x = -half + (static_cast<float>(cx) + random.Next()) * cell;
				const float z = -half + (static_cast<float>(cz) + random.Next()) * cell;
				const float pick = random.Next(), size = random.Next(), turn = random.Next(), tint = random.Next();
				if (x >= half || z >= half) continue;
				const float coverage = Coverage(terrain, type.Ground, x, z);
				if (pick >= coverage * coverage) continue;   // thinner towards the edge of the paint
				float height;
				glm::vec3 normal;
				if (!Terrain::Sample(terrain, x, z, height, normal) || normal.y < minUp) continue;

				const float scale = glm::mix(type.MinScale, std::max(type.MaxScale, type.MinScale), size);
				glm::mat4 model = glm::translate(glm::mat4(1.0f), { x, height, z });
				if (type.AlignToGround)
				{
					const glm::vec3 right = glm::normalize(glm::cross(normal, glm::vec3(0.0f, 0.0f, 1.0f)));
					model = model * glm::mat4(glm::mat3(right, normal, glm::cross(right, normal)));
				}
				model = glm::rotate(model, turn * glm::two_pi<float>(), { 0.0f, 1.0f, 0.0f });
				model = glm::scale(model, glm::vec3(scale));
				const size_t tx = static_cast<size_t>(std::clamp(static_cast<int>((x + half) / kChunkSize), 0, tiles - 1));
				const size_t tz = static_cast<size_t>(std::clamp(static_cast<int>((z + half) / kChunkSize), 0, tiles - 1));
				byTile[tz * static_cast<size_t>(tiles) + tx].push_back({ model, 0.8f + 0.4f * tint });
			}
		}

		const float meshReach = type.MeshAsset ? std::max(glm::length(type.MeshAsset->GetBoundsMin()), glm::length(type.MeshAsset->GetBoundsMax())) : 1.0f;
		const float reach = std::max(type.MaxScale, type.MinScale) * meshReach;
		for (const std::vector<Instance>& tile : byTile)
		{
			if (tile.empty()) continue;
			glm::vec3 lo(tile[0].Model[3]), hi = lo;
			for (const Instance& i : tile)
			{
				lo = glm::min(lo, glm::vec3(i.Model[3]));
				hi = glm::max(hi, glm::vec3(i.Model[3]));
			}
			result.Chunks.push_back({ static_cast<uint32>(result.Instances.size()), static_cast<uint32>(tile.size()), (lo + hi) * 0.5f, glm::length(hi - lo) * 0.5f + reach });
			result.Instances.insert(result.Instances.end(), tile.begin(), tile.end());
		}
		return result;
	}

	const FoliageColliders* GetColliders(const TerrainComponent& terrain, FoliageComponent& foliage)
	{
		uint64 key = 1;
		for (const FoliageComponent::Type& type : foliage.Types)
		{
			if (type.CollisionRadius > 0.0f) key = (key ^ Key(terrain, type)) * 1099511628211ull;
		}
		if (key == 1) { foliage.Colliders.reset(); foliage.CollidersKey = 0; return nullptr; }
		if (key == foliage.CollidersKey) return foliage.Colliders.get();

		auto colliders = std::make_shared<FoliageColliders>();
		for (const FoliageComponent::Type& type : foliage.Types)
		{
			if (type.CollisionRadius <= 0.0f) continue;
			for (const Instance& instance : Generate(terrain, type).Instances)
			{
				const float scale = glm::length(glm::vec3(instance.Model[1]));
				const glm::vec3 foot(instance.Model[3]), up = glm::vec3(instance.Model[1]) / scale;
				const float radius = type.CollisionRadius * scale, height = type.CollisionHeight * scale;
				const float top = height - radius;   // the upper ball's centre
				colliders->Capsules.push_back({ foot + up * std::min(radius, top), foot + up * top, radius });
			}
		}
		// The grid: each capsule in all the cells it reaches.
		FoliageColliders& c = *colliders;
		c.Half = terrain.Size * 0.5f;
		c.Cells = std::clamp(static_cast<int>(std::ceil(terrain.Size / c.Cell)), 1, 512);
		c.Cell = terrain.Size / static_cast<float>(c.Cells);
		c.Start.assign(static_cast<size_t>(c.Cells) * static_cast<size_t>(c.Cells) + 1, 0);
		auto eachCell = [&](const FoliageColliders::Capsule& capsule, auto&& fn)
		{
			const glm::vec3 lo = glm::min(capsule.A, capsule.B) - capsule.Radius, hi = glm::max(capsule.A, capsule.B) + capsule.Radius;
			for (int z = c.CellOf(lo.z); z <= c.CellOf(hi.z); ++z)
				for (int x = c.CellOf(lo.x); x <= c.CellOf(hi.x); ++x) fn(static_cast<size_t>(z) * static_cast<size_t>(c.Cells) + static_cast<size_t>(x));
		};
		for (size_t i = 0; i < c.Capsules.size(); ++i)
		{
			const glm::vec3 lo = glm::min(c.Capsules[i].A, c.Capsules[i].B) - c.Capsules[i].Radius, hi = glm::max(c.Capsules[i].A, c.Capsules[i].B) + c.Capsules[i].Radius;
			c.Min = i == 0 ? lo : glm::min(c.Min, lo);
			c.Max = i == 0 ? hi : glm::max(c.Max, hi);
			eachCell(c.Capsules[i], [&](size_t cell) { ++c.Start[cell + 1]; });
		}
		for (size_t i = 1; i < c.Start.size(); ++i) c.Start[i] += c.Start[i - 1];
		c.Items.resize(c.Start.back());
		std::vector<uint32> next(c.Start.begin(), c.Start.end() - 1);
		for (size_t i = 0; i < c.Capsules.size(); ++i) eachCell(c.Capsules[i], [&](size_t cell) { c.Items[next[cell]++] = static_cast<uint32>(i); });

		foliage.Colliders = std::move(colliders);
		foliage.CollidersKey = key;
		return foliage.Colliders.get();
	}

	uint64 Key(const TerrainComponent& terrain, const FoliageComponent::Type& type)
	{
		uint64 hash = 14695981039346656037ull;
		auto add = [&](const auto& value)
		{
			unsigned char bytes[sizeof(value)];
			std::memcpy(bytes, &value, sizeof(value));
			for (unsigned char b : bytes) hash = (hash ^ b) * 1099511628211ull;
		};
		add(terrain.Version); add(terrain.PaintVersion); add(terrain.Size); add(terrain.Height); add(terrain.Resolution);
		add(type.Density); add(type.MinScale); add(type.MaxScale); add(type.MaxSlope); add(type.Ground); add(type.Seed); add(type.AlignToGround);
		add(type.Color); add(type.Roughness); add(type.Sway); add(type.ViewDistance); add(type.AlphaCutoff);
		add(type.CollisionRadius); add(type.CollisionHeight);
		add(type.MeshAsset.get()); add(type.Texture.get());
		return hash;
	}
}
