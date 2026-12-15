#include "Mesh.h"
#include "MeshUtils.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <cstddef>

#include <glm/gtc/constants.hpp>

using namespace TNgine;

Mesh::Mesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name, bool outline)
	: m_IndexCount(static_cast<uint32>(indices.size())), m_Name(name), m_VertexCount(vertices.size())
{
	ComputeCpuData(vertices, outline ? indices : std::vector<uint32>{});
	if (!outline) m_CpuVertices = vertices;   // generated meshes may be updated (UpdateVertices)
}

Mesh::Mesh(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name, bool outline)
	: Mesh(vertices, indices, name, outline)
{
	Upload(device, vertices, indices);
}

void Mesh::EnableVertexUpdates(RHIDevice& device)
{
	if (!m_Dynamic.empty() || m_CpuVertices.size() != m_VertexCount || m_VertexCount == 0) return;
	const uint32 count = device.GetFramesInFlight() + 1;
	for (uint32 i = 0; i < count; ++i)
	{
		BufferDesc desc;
		desc.Size = m_CpuVertices.size() * sizeof(MeshVertex);
		desc.Usage = BufferUsage::Vertex;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.InitialData = m_CpuVertices.data();
		desc.DebugName = m_Name + " VB " + std::to_string(i);
		Ref<RHIBuffer> buffer = device.CreateBuffer(desc);
		if (!buffer) { m_Dynamic.clear(); return; }
		m_Dynamic.push_back(buffer);
	}
	m_DynamicStale.assign(m_Dynamic.size(), glm::uvec2(0u));
	m_DynamicCurrent = 0;
}

void Mesh::UpdateVertices(uint32 first, const std::vector<MeshVertex>& vertices)
{
	if (vertices.empty() || first >= m_CpuVertices.size()) return;
	const uint32 end = std::min<uint32>(first + static_cast<uint32>(vertices.size()), static_cast<uint32>(m_CpuVertices.size()));
	std::copy(vertices.begin(), vertices.begin() + (end - first), m_CpuVertices.begin() + first);
	for (uint32 i = first; i < end; ++i)
	{
		m_BoundsMin = glm::min(m_BoundsMin, m_CpuVertices[i].Position);
		m_BoundsMax = glm::max(m_BoundsMax, m_CpuVertices[i].Position);
	}
	if (m_Dynamic.empty()) return;

	// Every buffer now misses this range; the next one in turn (the GPU is done with it: it was
	// last drawn at least a full ring of frames ago) catches up on all it missed.
	for (glm::uvec2& stale : m_DynamicStale)
	{
		stale = stale.x >= stale.y ? glm::uvec2(first, end) : glm::uvec2(std::min(stale.x, first), std::max(stale.y, end));
	}
	m_DynamicCurrent = (m_DynamicCurrent + 1) % static_cast<uint32>(m_Dynamic.size());
	glm::uvec2& range = m_DynamicStale[m_DynamicCurrent];
	m_Dynamic[m_DynamicCurrent]->Upload(m_CpuVertices.data() + range.x, DeviceSize(range.y - range.x) * sizeof(MeshVertex), DeviceSize(range.x) * sizeof(MeshVertex));
	range = glm::uvec2(0u);
}

Mesh::Mesh(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name)
	: Mesh(vertices, indices, name, true)
{
	Upload(device, vertices, indices);
}

void Mesh::ComputeCpuData(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices)
{
	// Local bounds (picking, culling, editor boxes).
	if (!vertices.empty())
	{
		m_BoundsMin = m_BoundsMax = vertices[0].Position;
		for (const MeshVertex& v : vertices)
		{
			m_BoundsMin = glm::min(m_BoundsMin, v.Position);
			m_BoundsMax = glm::max(m_BoundsMax, v.Position);
		}
	}

	// Kept on the CPU for editor outlines (selection, debug draw).
	m_Outline = MeshUtils::ComputeOutlineEdges(vertices, indices);

	if (indices.empty()) return;
	m_CollisionPositions.reserve(vertices.size());
	for (const MeshVertex& v : vertices) m_CollisionPositions.push_back(v.Position);
	m_CollisionIndices = indices;
}

const TriangleMesh* Mesh::GetTriangles() const
{
	if (!m_CollisionIndices.empty())
	{
		m_Triangles = std::make_shared<TriangleMesh>(std::move(m_CollisionPositions), m_CollisionIndices);
		m_CollisionPositions = {};
		m_CollisionIndices = {};
	}
	return m_Triangles && !m_Triangles->GetTriangles().empty() ? m_Triangles.get() : nullptr;
}

void Mesh::SetMorphTargets(RHIDevice* device, const std::vector<MorphTarget>& targets)
{
	m_MorphNames.clear();
	m_MorphReach.clear();
	m_MorphBuffer.reset();
	std::vector<glm::vec4> data(targets.size() * m_VertexCount * 2, glm::vec4(0.0f));
	for (size_t t = 0; t < targets.size(); ++t)
	{
		float reach = 0.0f;
		for (size_t v = 0; v < m_VertexCount; ++v)
		{
			glm::vec4* out = &data[(t * m_VertexCount + v) * 2];
			if (v < targets[t].Positions.size()) out[0] = glm::vec4(targets[t].Positions[v], 0.0f);
			if (v < targets[t].Normals.size()) out[1] = glm::vec4(targets[t].Normals[v], 0.0f);
			reach = std::max(reach, glm::length(glm::vec3(out[0])));
		}
		m_MorphNames.push_back(targets[t].Name);
		m_MorphReach.push_back(reach);
	}
	if (!device || data.empty()) return;
	BufferDesc desc;
	desc.Size = data.size() * sizeof(glm::vec4);
	desc.Usage = BufferUsage::Storage;
	desc.Memory = MemoryUsage::GPUOnly;
	desc.InitialData = data.data();
	desc.DebugName = m_Name + " Morphs";
	m_MorphBuffer = device->CreateBuffer(desc);
}

void Mesh::SetSkin(RHIDevice* device, const std::vector<SkinVertex>& skin, uint32 perVertex)
{
	m_SkinPerVertex = std::max(perVertex, 1u);
	m_SkinCount = skin.size() / m_SkinPerVertex;
	m_SkinBuffer.reset();
	if (!device || skin.empty()) return;
	BufferDesc desc;
	desc.Size = skin.size() * sizeof(SkinVertex);
	desc.Usage = BufferUsage::Storage;
	desc.Memory = MemoryUsage::GPUOnly;
	desc.InitialData = skin.data();
	desc.DebugName = m_Name + " Skin";
	m_SkinBuffer = device->CreateBuffer(desc);
}

void Mesh::Upload(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices)
{
	BufferDesc vb;
	vb.Size = vertices.size() * sizeof(MeshVertex);
	vb.Usage = BufferUsage::Vertex;
	vb.Memory = MemoryUsage::GPUOnly;
	vb.InitialData = vertices.data();
	vb.DebugName = m_Name + " VB";
	m_VertexBuffer = device.CreateBuffer(vb);

	BufferDesc ib;
	ib.Size = indices.size() * sizeof(uint32);
	ib.Usage = BufferUsage::Index;
	ib.Memory = MemoryUsage::GPUOnly;
	ib.InitialData = indices.data();
	ib.DebugName = m_Name + " IB";
	m_IndexBuffer = device.CreateBuffer(ib);
}

VertexLayout Mesh::GetVertexLayout()
{
	VertexLayout layout;
	layout.Buffers.push_back({ 0, static_cast<uint32>(sizeof(MeshVertex)), VertexInputRate::PerVertex });
	layout.Attributes = {
		{ 0, 0, RHIFormat::RGB32_FLOAT, static_cast<uint32>(offsetof(MeshVertex, Position)) },
		{ 1, 0, RHIFormat::RGB32_FLOAT, static_cast<uint32>(offsetof(MeshVertex, Normal)) },
		{ 2, 0, RHIFormat::RG32_FLOAT,  static_cast<uint32>(offsetof(MeshVertex, UV)) },
	};
	return layout;
}

MeshData MeshFactory::CubeData(float size)
{
	const float h = size * 0.5f;

	struct Face { glm::vec3 Normal, U, V; };
	// U x V = Normal, so (0,0) (1,0) (1,1) (0,1) is counter-clockwise seen from outside.
	const Face faces[6] = {
		{ {  0,  0,  1 }, {  1, 0,  0 }, { 0, 1,  0 } },
		{ {  0,  0, -1 }, { -1, 0,  0 }, { 0, 1,  0 } },
		{ {  1,  0,  0 }, {  0, 0, -1 }, { 0, 1,  0 } },
		{ { -1,  0,  0 }, {  0, 0,  1 }, { 0, 1,  0 } },
		{ {  0,  1,  0 }, {  1, 0,  0 }, { 0, 0, -1 } },
		{ {  0, -1,  0 }, {  1, 0,  0 }, { 0, 0,  1 } },
	};

	std::vector<MeshVertex> vertices;
	std::vector<uint32> indices;

	for (const Face& f : faces)
	{
		const uint32 base = static_cast<uint32>(vertices.size());
		const glm::vec3 c = f.Normal * h;
		vertices.push_back({ c - f.U * h - f.V * h, f.Normal, { 0, 1 } });
		vertices.push_back({ c + f.U * h - f.V * h, f.Normal, { 1, 1 } });
		vertices.push_back({ c + f.U * h + f.V * h, f.Normal, { 1, 0 } });
		vertices.push_back({ c - f.U * h + f.V * h, f.Normal, { 0, 0 } });
		indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
	}

	return { std::move(vertices), std::move(indices) };
}

MeshData MeshFactory::PlaneData(float size, uint32 subdivisions)
{
	subdivisions = std::max(1u, subdivisions);
	const float h = size * 0.5f;

	std::vector<MeshVertex> vertices;
	std::vector<uint32> indices;

	for (uint32 z = 0; z <= subdivisions; ++z)
	{
		for (uint32 x = 0; x <= subdivisions; ++x)
		{
			const float u = static_cast<float>(x) / subdivisions;
			const float v = static_cast<float>(z) / subdivisions;
			vertices.push_back({ { -h + u * size, 0.0f, -h + v * size }, { 0, 1, 0 }, { u * subdivisions, v * subdivisions } });
		}
	}

	const uint32 row = subdivisions + 1;
	for (uint32 z = 0; z < subdivisions; ++z)
	{
		for (uint32 x = 0; x < subdivisions; ++x)
		{
			const uint32 i0 = z * row + x;
			const uint32 i1 = i0 + 1;
			const uint32 i2 = i0 + row;
			const uint32 i3 = i2 + 1;
			// Counter-clockwise seen from above (+Y).
			indices.insert(indices.end(), { i0, i2, i3, i0, i3, i1 });
		}
	}

	return { std::move(vertices), std::move(indices) };
}

MeshData MeshFactory::SphereData(float radius, uint32 segments, uint32 rings)
{
	segments = std::max(3u, segments);
	rings = std::max(2u, rings);

	std::vector<MeshVertex> vertices;
	std::vector<uint32> indices;

	for (uint32 r = 0; r <= rings; ++r)
	{
		const float v = static_cast<float>(r) / rings;
		const float phi = v * glm::pi<float>();             // 0 at the north pole
		for (uint32 s = 0; s <= segments; ++s)
		{
			const float u = static_cast<float>(s) / segments;
			const float theta = u * glm::two_pi<float>();
			const glm::vec3 n{ std::sin(phi) * std::cos(theta), std::cos(phi), -std::sin(phi) * std::sin(theta) };
			vertices.push_back({ n * radius, n, { u, v } });
		}
	}

	const uint32 row = segments + 1;
	for (uint32 r = 0; r < rings; ++r)
	{
		for (uint32 s = 0; s < segments; ++s)
		{
			const uint32 i0 = r * row + s;
			const uint32 i1 = i0 + 1;
			const uint32 i2 = i0 + row;
			const uint32 i3 = i2 + 1;
			indices.insert(indices.end(), { i0, i2, i1, i1, i2, i3 });
		}
	}

	return { std::move(vertices), std::move(indices) };
}

namespace
{
	// A point of an outline turned around Y (top to bottom): radius and height, and its normal.
	struct ProfilePoint { glm::vec2 Position; glm::vec2 Normal; };

	void Lathe(MeshData& out, const std::vector<ProfilePoint>& profile, uint32 segments)
	{
		const uint32 base = static_cast<uint32>(out.Vertices.size());
		segments = std::max(3u, segments);
		const uint32 row = segments + 1;
		for (size_t r = 0; r < profile.size(); ++r)
		{
			const glm::vec2 normal = glm::normalize(profile[r].Normal);
			for (uint32 s = 0; s <= segments; ++s)
			{
				const float u = static_cast<float>(s) / static_cast<float>(segments);
				const float theta = u * glm::two_pi<float>();
				const glm::vec3 around(std::cos(theta), 0.0f, -std::sin(theta));
				out.Vertices.push_back({ around * profile[r].Position.x + glm::vec3(0.0f, profile[r].Position.y, 0.0f),
					around * normal.x + glm::vec3(0.0f, normal.y, 0.0f), { u, static_cast<float>(r) / static_cast<float>(profile.size() - 1) } });
			}
		}
		for (uint32 r = 0; r + 1 < profile.size(); ++r)
		{
			if (profile[r].Position == profile[r + 1].Position) continue;   // a sharp edge: two normals, no surface
			for (uint32 s = 0; s < segments; ++s)
			{
				const uint32 i0 = base + r * row + s, i1 = i0 + 1, i2 = i0 + row, i3 = i2 + 1;
				// (a ring on the axis is one point: one triangle per segment instead of two)
				if (profile[r + 1].Position.x > 0.0f) out.Indices.insert(out.Indices.end(), { i0, i2, i3 });
				if (profile[r].Position.x > 0.0f) out.Indices.insert(out.Indices.end(), { i0, i3, i1 });
			}
		}
	}
}

Ref<Mesh> MeshFactory::Create(RHIDevice& device, const MeshData& data, const std::string& name)
{
	return std::make_shared<Mesh>(device, data.Vertices, data.Indices, name);
}

MeshData MeshFactory::CylinderData(float radius, float height, uint32 segments)
{
	const float h = height * 0.5f;
	MeshData data;
	Lathe(data, { { { 0, h }, { 0, 1 } }, { { radius, h }, { 0, 1 } }, { { radius, h }, { 1, 0 } }, { { radius, -h }, { 1, 0 } },
		{ { radius, -h }, { 0, -1 } }, { { 0, -h }, { 0, -1 } } }, segments);
	return data;
}

MeshData MeshFactory::ConeData(float radius, float height, uint32 segments)
{
	const float h = height * 0.5f;
	MeshData data;
	Lathe(data, { { { 0, h }, { height, radius } }, { { radius, -h }, { height, radius } }, { { radius, -h }, { 0, -1 } }, { { 0, -h }, { 0, -1 } } }, segments);
	return data;
}

MeshData MeshFactory::CapsuleData(float radius, float height, uint32 segments, uint32 rings)
{
	const float straight = std::max(height * 0.5f - radius, 0.0f);
	rings = std::max(2u, rings);
	std::vector<ProfilePoint> profile;
	for (int end = 0; end < 2; ++end)
	{
		for (uint32 r = 0; r <= rings; ++r)
		{
			const float phi = glm::half_pi<float>() * (static_cast<float>(end) + static_cast<float>(r) / static_cast<float>(rings));
			glm::vec2 n(std::sin(phi), std::cos(phi));
			if ((end == 0 && r == 0) || (end == 1 && r == rings)) n.x = 0.0f;   // exactly on the axis
			profile.push_back({ n * radius + glm::vec2(0.0f, end == 0 ? straight : -straight), n });
		}
	}
	MeshData data;
	Lathe(data, profile, segments);
	return data;
}

MeshData MeshFactory::GrassData()
{
	MeshData data;
	const int blades = 9;
	for (int b = 0; b < blades; ++b)
	{
		// Around the middle, each leaning its own way, tall and short ones.
		const float turn = static_cast<float>(b) * 2.39996f;
		const float away = 0.03f + 0.15f * std::sqrt(static_cast<float>(b) / static_cast<float>(blades));
		const glm::vec3 lean(std::cos(turn), 0.0f, std::sin(turn));
		const glm::vec3 side(-lean.z, 0.0f, lean.x);
		const float height = 0.34f + 0.16f * static_cast<float>((b * 5) % blades) / static_cast<float>(blades);
		const uint32 base = static_cast<uint32>(data.Vertices.size());
		const int steps = 3;
		for (int i = 0; i <= steps; ++i)
		{
			const float t = static_cast<float>(i) / static_cast<float>(steps);
			const glm::vec3 centre = lean * (away + 0.22f * t * t) + glm::vec3(0.0f, height * t, 0.0f);
			const float width = 0.018f * (1.0f - t * 0.95f);
			// Mostly up: a field is lit like the ground it grows on, not blade by blade.
			const glm::vec3 normal = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + lean * 0.35f);
			data.Vertices.push_back({ centre - side * width, normal, { 0.0f, 1.0f - t } });
			data.Vertices.push_back({ centre + side * width, normal, { 1.0f, 1.0f - t } });
		}
		for (uint32 i = 0; i < static_cast<uint32>(steps); ++i)
		{
			const uint32 v = base + i * 2;
			data.Indices.insert(data.Indices.end(), { v, v + 2, v + 1, v + 1, v + 2, v + 3 });
		}
	}
	return data;
}

MeshData MeshFactory::PineData()
{
	MeshData data;
	Lathe(data, { { { 0.12f, 1.2f }, { 1, 0 } }, { { 0.16f, -0.2f }, { 1, 0 } } }, 7);   // the trunk, a little into the ground
	const glm::vec3 tiers[] = { { 0.55f, 4.0f, 2.6f }, { 0.85f, 3.2f, 1.65f }, { 1.15f, 2.3f, 0.7f } };   // radius, top, bottom
	for (const glm::vec3& tier : tiers)
	{
		const float run = tier.y - tier.z;
		Lathe(data, { { { 0, tier.y }, { run, tier.x } }, { { tier.x, tier.z }, { run, tier.x } }, { { tier.x, tier.z }, { 0, -1 } }, { { 0, tier.z + 0.25f }, { 0, -1 } } }, 9);
	}
	return data;
}

Ref<Mesh> MeshFactory::CreateCube(RHIDevice& device, float size)
{
	const MeshData data = CubeData(size);
	return std::make_shared<Mesh>(device, data.Vertices, data.Indices, "Cube");
}

Ref<Mesh> MeshFactory::CreatePlane(RHIDevice& device, float size, uint32 subdivisions)
{
	const MeshData data = PlaneData(size, subdivisions);
	return std::make_shared<Mesh>(device, data.Vertices, data.Indices, "Plane");
}

Ref<Mesh> MeshFactory::CreateSphere(RHIDevice& device, float radius, uint32 segments, uint32 rings)
{
	const MeshData data = SphereData(radius, segments, rings);
	return std::make_shared<Mesh>(device, data.Vertices, data.Indices, "Sphere");
}
