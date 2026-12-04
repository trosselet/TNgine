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
}

void Mesh::SetSkin(RHIDevice* device, const std::vector<SkinVertex>& skin)
{
	m_SkinCount = skin.size();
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
