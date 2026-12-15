#ifndef MESH_H__INCLUDED
#define MESH_H__INCLUDED

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>

#include "TriangleMesh.h"

namespace TNgine
{
	struct MeshVertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec2 UV;
	};

	// Skinning of a vertex (glTF JOINTS_0 / WEIGHTS_0): up to 4 joints of the skin and their
	// weights (summing to 1). Kept apart from MeshVertex: only skinned meshes pay for it.
	struct SkinVertex
	{
		glm::uvec4 Joints = glm::uvec4(0u);
		glm::vec4 Weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
	};

	// A shape the mesh can take (glTF morph target: a smile, closed eyes): how far each vertex moves
	// from the base shape at full weight. Several add up.
	struct MorphTarget
	{
		std::string Name;
		std::vector<glm::vec3> Positions;   // one per vertex
		std::vector<glm::vec3> Normals;     // one per vertex, or empty
	};

	// GPU geometry: one vertex buffer + one 32-bit index buffer.
	class Mesh
	{
	public:
		Mesh(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name);
		// outline: compute the editor outline (feature edges); off for big generated meshes (terrains).
		Mesh(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name, bool outline);
		// CPU-only mesh (no GPU buffers, IsValid() is false): bounds and outline for headless tools,
		// servers and unit tests. The renderer skips it.
		Mesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, const std::string& name, bool outline = true);

		RHIBuffer* GetVertexBuffer() const { return m_Dynamic.empty() ? m_VertexBuffer.get() : m_Dynamic[m_DynamicCurrent].get(); }

		// Vertices the CPU rewrites often (a terrain being sculpted): CPU-visible vertex buffers, one
		// more than the frames in flight, written in turn, so the GPU never reads one being written.
		// Each update sends only the changed range (plus what the buffer missed since it was last written).
		void EnableVertexUpdates(RHIDevice& device);
		bool HasVertexUpdates() const { return !m_Dynamic.empty(); }
		size_t GetVertexCount() const { return m_VertexCount; }
		const std::vector<MeshVertex>& GetCpuVertices() const { return m_CpuVertices; }   // generated meshes (outline off)
		// Replaces `vertices.size()` vertices from `first` on (bounds grow to hold them).
		void UpdateVertices(uint32 first, const std::vector<MeshVertex>& vertices);
		RHIBuffer* GetIndexBuffer() const { return m_IndexBuffer.get(); }
		uint32 GetIndexCount() const { return m_IndexCount; }
		const std::string& GetName() const { return m_Name; }
		bool IsValid() const { return m_VertexBuffer && m_IndexBuffer; }

		// Skinned meshes: the per-vertex joints and weights, a storage buffer the vertex shaders
		// read by vertex index (null on the CPU-only path). Count 0: not skinned.
		// perVertex: how many in a row belong to each vertex (1: 4 joints, 2: 8 joints).
		void SetSkin(RHIDevice* device, const std::vector<SkinVertex>& skin, uint32 perVertex = 1);
		RHIBuffer* GetSkinBuffer() const { return m_SkinBuffer.get(); }
		size_t GetSkinVertexCount() const { return m_SkinCount; }
		uint32 GetSkinPerVertex() const { return m_SkinPerVertex; }

		// Morph targets: one storage buffer, target after target, two vec4 per vertex (position, normal).
		void SetMorphTargets(RHIDevice* device, const std::vector<MorphTarget>& targets);
		RHIBuffer* GetMorphBuffer() const { return m_MorphBuffer.get(); }
		const std::vector<std::string>& GetMorphNames() const { return m_MorphNames; }
		float GetMorphReach(size_t target) const { return target < m_MorphReach.size() ? m_MorphReach[target] : 0.0f; }   // its longest move

		// Axis-aligned bounds in mesh space.
		const glm::vec3& GetBoundsMin() const { return m_BoundsMin; }
		const glm::vec3& GetBoundsMax() const { return m_BoundsMax; }
		// Shape outline (feature edges, MeshUtils::ComputeOutlineEdges) as a line list in mesh space.
		const std::vector<glm::vec3>& GetOutline() const { return m_Outline; }
		// Its triangles for collisions, sorted on first use (null: a generated mesh without outline, or empty).
		const TriangleMesh* GetTriangles() const;

		// Vertex layout matching MeshVertex (Shaders/Engine/mesh.vert).
		static VertexLayout GetVertexLayout();

	private:
		void ComputeCpuData(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices);
		void Upload(RHIDevice& device, const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices);

	private:
		Ref<RHIBuffer> m_VertexBuffer;
		Ref<RHIBuffer> m_IndexBuffer;
		Ref<RHIBuffer> m_SkinBuffer;
		size_t m_SkinCount = 0;
		uint32 m_SkinPerVertex = 1;
		Ref<RHIBuffer> m_MorphBuffer;
		std::vector<std::string> m_MorphNames;
		std::vector<float> m_MorphReach;
		uint32 m_IndexCount = 0;
		glm::vec3 m_BoundsMin = glm::vec3(0.0f);
		glm::vec3 m_BoundsMax = glm::vec3(0.0f);
		std::vector<glm::vec3> m_Outline;
		mutable std::vector<glm::vec3> m_CollisionPositions;   // until GetTriangles takes them
		mutable std::vector<uint32> m_CollisionIndices;
		mutable Ref<TriangleMesh> m_Triangles;
		std::string m_Name;
		size_t m_VertexCount = 0;
		// Updatable vertices: the CPU copy, the ring of buffers, the range each one still misses.
		std::vector<MeshVertex> m_CpuVertices;
		std::vector<Ref<RHIBuffer>> m_Dynamic;
		std::vector<glm::uvec2> m_DynamicStale;   // [first, end) per buffer (empty: first >= end)
		uint32 m_DynamicCurrent = 0;
	};

	// Geometry on the CPU (before any GPU upload).
	struct MeshData
	{
		std::vector<MeshVertex> Vertices;
		std::vector<uint32> Indices;
		std::vector<SkinVertex> Skin;   // when skinned: SkinPerVertex for each vertex, else empty
		uint32 SkinPerVertex = 1;       // 1: up to 4 joints a vertex, 2: up to 8
		std::vector<MorphTarget> Morphs;
	};

	// Procedural primitives (centred on the origin, counter-clockwise, Y up).
	class MeshFactory
	{
	public:
		// GPU meshes.
		static Ref<Mesh> CreateCube(RHIDevice& device, float size = 1.0f);
		static Ref<Mesh> CreatePlane(RHIDevice& device, float size = 1.0f, uint32 subdivisions = 1);
		static Ref<Mesh> CreateSphere(RHIDevice& device, float radius = 0.5f, uint32 segments = 32, uint32 rings = 16);

		static Ref<Mesh> Create(RHIDevice& device, const MeshData& data, const std::string& name);

		// The same geometry without a device (tools, tests, custom processing).
		static MeshData CubeData(float size = 1.0f);
		static MeshData PlaneData(float size = 1.0f, uint32 subdivisions = 1);
		static MeshData SphereData(float radius = 0.5f, uint32 segments = 32, uint32 rings = 16);
		static MeshData CylinderData(float radius = 0.5f, float height = 1.0f, uint32 segments = 32);
		static MeshData ConeData(float radius = 0.5f, float height = 1.0f, uint32 segments = 32);
		static MeshData CapsuleData(float radius = 0.5f, float height = 2.0f, uint32 segments = 32, uint32 rings = 8);   // end to end
		// Plants, standing on y = 0: a tuft of bent blades (0.5 m), a low-poly conifer (4 m).
		static MeshData GrassData();
		static MeshData PineData();
	};
}

#endif // !MESH_H__INCLUDED
