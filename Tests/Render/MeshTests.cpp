#include <set>
#include <utility>

#include <doctest/doctest.h>

#include <Render/Mesh/MeshUtils.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	size_t EdgeCount(const std::vector<glm::vec3>& lines) { return lines.size() / 2; }

	bool AllIndicesValid(const MeshData& data)
	{
		for (uint32 index : data.Indices)
		{
			if (index >= data.Vertices.size()) return false;
		}
		return data.Indices.size() % 3 == 0;
	}
}

TEST_SUITE("Mesh")
{
	TEST_CASE("Primitive geometry is well formed")
	{
		const MeshData cube = MeshFactory::CubeData();
		CHECK(cube.Vertices.size() == 24);   // 4 per face: flat normals
		CHECK(cube.Indices.size() == 36);
		CHECK(AllIndicesValid(cube));

		const MeshData plane = MeshFactory::PlaneData(2.0f, 4);
		CHECK(plane.Vertices.size() == 25);
		CHECK(plane.Indices.size() == 4 * 4 * 6);
		CHECK(AllIndicesValid(plane));

		const MeshData sphere = MeshFactory::SphereData(0.5f, 16, 8);
		CHECK(AllIndicesValid(sphere));
		for (const MeshVertex& v : sphere.Vertices)
		{
			CHECK(glm::length(v.Position) == doctest::Approx(0.5f));
			CHECK(glm::length(v.Normal) == doctest::Approx(1.0f));
		}
	}

	TEST_CASE("Cube triangles face outwards (counter-clockwise)")
	{
		const MeshData cube = MeshFactory::CubeData();
		for (size_t i = 0; i < cube.Indices.size(); i += 3)
		{
			const MeshVertex& a = cube.Vertices[cube.Indices[i]];
			const MeshVertex& b = cube.Vertices[cube.Indices[i + 1]];
			const MeshVertex& c = cube.Vertices[cube.Indices[i + 2]];
			const glm::vec3 faceNormal = glm::cross(b.Position - a.Position, c.Position - a.Position);
			CHECK(glm::dot(faceNormal, a.Normal) > 0.0f);
		}
	}

	TEST_CASE("CPU mesh: bounds, no GPU buffers")
	{
		const Ref<Mesh> cube = Tests::MakeCube();
		CHECK(Near(cube->GetBoundsMin(), glm::vec3(-0.5f)));
		CHECK(Near(cube->GetBoundsMax(), glm::vec3(0.5f)));
		CHECK_FALSE(cube->IsValid());   // the renderer skips it
		CHECK(cube->GetIndexCount() == 36);

		const Ref<Mesh> plane = Tests::MakePlane();
		CHECK(plane->GetBoundsMin().y == doctest::Approx(0.0f));
		CHECK(plane->GetBoundsMax().y == doctest::Approx(0.0f));
	}

	TEST_CASE("Outline: a cube has its 12 edges, no face diagonals")
	{
		const MeshData cube = MeshFactory::CubeData();
		const auto lines = MeshUtils::ComputeOutlineEdges(cube.Vertices, cube.Indices);
		CHECK(EdgeCount(lines) == 12);

		for (size_t i = 0; i < lines.size(); i += 2)
		{
			CHECK(glm::length(lines[i + 1] - lines[i]) == doctest::Approx(1.0f));   // diagonals would be 1.414
		}
	}

	TEST_CASE("Outline: a subdivided plane keeps only its border")
	{
		const MeshData plane = MeshFactory::PlaneData(1.0f, 8);
		const auto lines = MeshUtils::ComputeOutlineEdges(plane.Vertices, plane.Indices);
		CHECK(EdgeCount(lines) == 4 * 8);

		for (const glm::vec3& p : lines)
		{
			const bool onBorder = Near(std::abs(p.x), 0.5f) || Near(std::abs(p.z), 0.5f);
			CHECK(onBorder);
		}
	}

	TEST_CASE("Outline: a sphere keeps its facets (parallels and meridians), not quad diagonals")
	{
		const uint32 segments = 16, rings = 8;
		const MeshData sphere = MeshFactory::SphereData(0.5f, segments, rings);
		const auto lines = MeshUtils::ComputeOutlineEdges(sphere.Vertices, sphere.Indices);

		// Meridians: segments * rings, parallels: segments * (rings - 1) (none at the poles).
		CHECK(EdgeCount(lines) == segments * rings + segments * (rings - 1));
	}

	TEST_CASE("Outline: degenerate input is safe")
	{
		CHECK(MeshUtils::ComputeOutlineEdges({}, {}).empty());

		// A single triangle: its 3 boundary edges.
		const std::vector<MeshVertex> triangle = { { { 0, 0, 0 }, {}, {} }, { { 1, 0, 0 }, {}, {} }, { { 0, 1, 0 }, {}, {} } };
		CHECK(EdgeCount(MeshUtils::ComputeOutlineEdges(triangle, { 0, 1, 2 })) == 3);

		// Collapsed triangle (two identical corners): ignored.
		const std::vector<MeshVertex> collapsed = { { { 0, 0, 0 }, {}, {} }, { { 0, 0, 0 }, {}, {} }, { { 0, 1, 0 }, {}, {} } };
		CHECK(MeshUtils::ComputeOutlineEdges(collapsed, { 0, 1, 2 }).empty());
	}

	TEST_CASE("MeshLibrary: lookup by name and reverse lookup")
	{
		const MeshLibrary library = Tests::MakeLibrary();
		const Ref<Mesh> cube = library.Get("cube");
		REQUIRE(cube != nullptr);
		CHECK(library.FindName(cube) == "cube");
		CHECK(library.Get("missing") == nullptr);
		CHECK(library.FindName(Tests::MakeCube()).empty());   // another instance is not registered
		CHECK(library.GetNames().size() == 3);
	}
}
