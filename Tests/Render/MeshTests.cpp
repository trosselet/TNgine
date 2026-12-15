#include <set>
#include <utility>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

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

	TEST_CASE("Cylinder, cone, capsule: the right size, closed, every face and normal outwards")
	{
		struct Shape { const char* Name; MeshData Data; glm::vec3 Half; float Volume; };
		const float pi = glm::pi<float>();
		const Shape shapes[] = {
			{ "cylinder", MeshFactory::CylinderData(0.5f, 2.0f, 64), { 0.5f, 1.0f, 0.5f }, pi * 0.25f * 2.0f },
			{ "cone", MeshFactory::ConeData(0.5f, 2.0f, 64), { 0.5f, 1.0f, 0.5f }, pi * 0.25f * 2.0f / 3.0f },
			{ "capsule", MeshFactory::CapsuleData(0.5f, 2.0f, 64, 24), { 0.5f, 1.0f, 0.5f }, pi * 0.25f * 1.0f + 4.0f / 3.0f * pi * 0.125f },
		};
		for (const Shape& shape : shapes)
		{
			CAPTURE(shape.Name);
			glm::vec3 lo(1e9f), hi(-1e9f);
			for (const MeshVertex& v : shape.Data.Vertices)
			{
				lo = glm::min(lo, v.Position);
				hi = glm::max(hi, v.Position);
				REQUIRE(glm::length(v.Normal) == doctest::Approx(1.0f));
			}
			CHECK(glm::length(hi - shape.Half) < 0.01f);
			CHECK(glm::length(lo + shape.Half) < 0.01f);
			// The signed volume is right only when the surface is closed and every triangle faces out.
			float volume = 0.0f;
			for (size_t i = 0; i < shape.Data.Indices.size(); i += 3)
			{
				const MeshVertex& a = shape.Data.Vertices[shape.Data.Indices[i]];
				const MeshVertex& b = shape.Data.Vertices[shape.Data.Indices[i + 1]];
				const MeshVertex& c = shape.Data.Vertices[shape.Data.Indices[i + 2]];
				const glm::vec3 face = glm::cross(b.Position - a.Position, c.Position - a.Position);
				REQUIRE(glm::length(face) > 1e-9f);   // no degenerate triangle
				REQUIRE(glm::dot(face, a.Normal + b.Normal + c.Normal) > 0.0f);
				volume += glm::dot(a.Position, glm::cross(b.Position, c.Position)) / 6.0f;
			}
			CHECK(volume == doctest::Approx(shape.Volume).epsilon(0.01));
		}
		// Plants stand on the ground.
		for (const MeshData& plant : { MeshFactory::GrassData(), MeshFactory::PineData() })
		{
			float top = 0.0f;
			for (const MeshVertex& v : plant.Vertices) top = std::max(top, v.Position.y);
			CHECK(top > 0.4f);
			for (uint32 index : plant.Indices) REQUIRE(index < plant.Vertices.size());
		}
	}
}
