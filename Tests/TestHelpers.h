#ifndef TNGINE_TEST_HELPERS_H__INCLUDED
#define TNGINE_TEST_HELPERS_H__INCLUDED

#include <cmath>
#include <filesystem>
#include <memory>
#include <string>

#include <doctest/doctest.h>
#include <glm/glm.hpp>

#include <Render/Mesh/Mesh.h>
#include <Render/Mesh/MeshLibrary.h>

namespace TNgine::Tests
{
	inline bool Near(float a, float b, float epsilon = 1e-4f) { return std::abs(a - b) <= epsilon; }

	inline bool Near(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f)
	{
		return Near(a.x, b.x, epsilon) && Near(a.y, b.y, epsilon) && Near(a.z, b.z, epsilon);
	}

	// CPU-only primitives (no GPU device needed): bounds, outline and picking work on them.
	inline Ref<Mesh> MakeCube() { auto d = MeshFactory::CubeData(); return std::make_shared<Mesh>(d.Vertices, d.Indices, "Cube"); }
	inline Ref<Mesh> MakePlane(uint32 subdivisions = 1) { auto d = MeshFactory::PlaneData(1.0f, subdivisions); return std::make_shared<Mesh>(d.Vertices, d.Indices, "Plane"); }
	inline Ref<Mesh> MakeSphere() { auto d = MeshFactory::SphereData(); return std::make_shared<Mesh>(d.Vertices, d.Indices, "Sphere"); }

	inline MeshLibrary MakeLibrary()
	{
		MeshLibrary library;
		library.Register("cube", MakeCube());
		library.Register("plane", MakePlane());
		library.Register("sphere", MakeSphere());
		return library;
	}

	// Unique temporary folder, removed with the object.
	struct TempDirectory
	{
		std::filesystem::path Path;

		TempDirectory()
		{
			static int counter = 0;
			Path = std::filesystem::temp_directory_path() / ("tngine_tests_" + std::to_string(std::rand()) + "_" + std::to_string(++counter));
			std::filesystem::create_directories(Path);
		}

		~TempDirectory()
		{
			std::error_code ec;
			std::filesystem::remove_all(Path, ec);
		}
	};
}

#endif // !TNGINE_TEST_HELPERS_H__INCLUDED
