#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <Scene/ScenePicking.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("Picking")
{
	TEST_CASE("Ray / AABB: hit, miss, inside, parallel")
	{
		const glm::vec3 boxMin(-1.0f), boxMax(1.0f);

		CHECK(IntersectRayAABB({ { 0, 0, 5 }, { 0, 0, -1 } }, boxMin, boxMax) == doctest::Approx(4.0f));
		CHECK(IntersectRayAABB({ { 0, 0, 5 }, { 0, 0, 1 } }, boxMin, boxMax) < 0.0f);     // pointing away
		CHECK(IntersectRayAABB({ { 3, 0, 5 }, { 0, 0, -1 } }, boxMin, boxMax) < 0.0f);    // passes beside
		CHECK(IntersectRayAABB({ { 0, 0, 0 }, { 1, 0, 0 } }, boxMin, boxMax) == doctest::Approx(0.0f));   // starts inside
		CHECK(IntersectRayAABB({ { 0, 2, 5 }, { 0, 0, -1 } }, boxMin, boxMax) < 0.0f);    // parallel above

		const glm::vec3 diagonal = glm::normalize(glm::vec3(-1.0f, -1.0f, -1.0f));
		CHECK(IntersectRayAABB({ { 5, 5, 5 }, diagonal }, boxMin, boxMax) == doctest::Approx(glm::length(glm::vec3(4.0f))));
	}

	TEST_CASE("ScreenPointToRay: centre looks forward, corners spread out")
	{
		const glm::mat4 view = glm::lookAt(glm::vec3(0, 0, 10), glm::vec3(0), glm::vec3(0, 1, 0));
		const glm::mat4 projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
		const glm::vec2 viewport(1600.0f, 900.0f);

		const Ray centre = ScreenPointToRay(viewport * 0.5f, viewport, view, projection);
		CHECK(Near(centre.Direction, { 0.0f, 0.0f, -1.0f }));
		CHECK(Near(centre.Origin, { 0.0f, 0.0f, 9.9f }, 1e-3f));   // on the near plane

		// Top-left pixel: up and to the left (screen Y points down).
		const Ray topLeft = ScreenPointToRay({ 0.0f, 0.0f }, viewport, view, projection);
		CHECK(topLeft.Direction.x < 0.0f);
		CHECK(topLeft.Direction.y > 0.0f);
		CHECK(glm::degrees(std::atan2(topLeft.Direction.y, -topLeft.Direction.z)) == doctest::Approx(30.0f).epsilon(0.01));
	}

	TEST_CASE("PickEntity: closest mesh, rotated and scaled boxes")
	{
		Scene scene;
		const Ref<Mesh> cube = Tests::MakeCube();

		Entity nearBox = scene.CreateEntity("Near");
		nearBox.GetTransform().Position = { 0.0f, 0.0f, 2.0f };
		nearBox.AddComponent<MeshRendererComponent>().MeshAsset = cube;

		Entity farBox = scene.CreateEntity("Far");
		farBox.GetTransform().Position = { 0.0f, 0.0f, -5.0f };
		farBox.AddComponent<MeshRendererComponent>().MeshAsset = cube;

		const Ray down = { { 0.0f, 0.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } };
		PickResult hit = PickEntity(scene, down);
		CHECK(hit.Hit == nearBox);
		CHECK(hit.Distance == doctest::Approx(7.5f));
		CHECK(Near(hit.Point, { 0.0f, 0.0f, 2.5f }));

		// Scaled 4x along X: a ray at x = 1.5 now hits it.
		nearBox.GetTransform().Scale = { 4.0f, 1.0f, 1.0f };
		CHECK(PickEntity(scene, { { 1.5f, 0.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit == nearBox);

		// Rotated 45 degrees: its corner points at the ray, the hit gets closer than the face would be.
		nearBox.GetTransform().Scale = glm::vec3(1.0f);
		nearBox.GetTransform().Rotation = { 0.0f, glm::quarter_pi<float>(), 0.0f };
		hit = PickEntity(scene, down);
		CHECK(hit.Hit == nearBox);
		CHECK(hit.Distance == doctest::Approx(8.0f - std::sqrt(0.5f)).epsilon(0.001));

		CHECK_FALSE(PickEntity(scene, { { 0.0f, 10.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit.IsValid());
	}

	TEST_CASE("PickEntity: flat planes, children, and mesh-less cameras / lights")
	{
		Scene scene;

		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Scale = { 10.0f, 1.0f, 10.0f };
		ground.AddComponent<MeshRendererComponent>().MeshAsset = Tests::MakePlane();
		CHECK(PickEntity(scene, { { 2.0f, 5.0f, 2.0f }, { 0.0f, -1.0f, 0.0f } }).Hit == ground);

		Entity parent = scene.CreateEntity("Parent");
		parent.GetTransform().Position = { 20.0f, 0.0f, 0.0f };
		Entity child = scene.CreateEntity("Child", parent);
		child.GetTransform().Position = { 0.0f, 3.0f, 0.0f };
		child.AddComponent<MeshRendererComponent>().MeshAsset = Tests::MakeSphere();
		CHECK(PickEntity(scene, { { 20.0f, 3.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit == child);

		Entity camera = scene.CreateEntity("Camera");
		camera.GetTransform().Position = { -20.0f, 2.0f, 0.0f };
		camera.AddComponent<CameraComponent>();
		CHECK(PickEntity(scene, { { -20.0f, 2.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit == camera);

		Entity sun = scene.CreateEntity("Sun");
		sun.GetTransform().Position = { -40.0f, 2.0f, 0.0f };
		sun.AddComponent<DirectionalLightComponent>();
		CHECK(PickEntity(scene, { { -40.0f, 2.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit == sun);

		Entity empty = scene.CreateEntity("Empty");   // nothing to click
		empty.GetTransform().Position = { -60.0f, 2.0f, 0.0f };
		CHECK_FALSE(PickEntity(scene, { { -60.0f, 2.0f, 10.0f }, { 0.0f, 0.0f, -1.0f } }).Hit.IsValid());
	}

	TEST_CASE("Inactive entities cannot be picked")
	{
		Scene scene;
		Entity box = scene.CreateEntity("Box");
		box.AddComponent<MeshRendererComponent>().MeshAsset = Tests::MakeCube();
		Entity lamp = scene.CreateEntity("Lamp");
		lamp.GetTransform().Position = { 3, 0, 0 };
		lamp.AddComponent<PointLightComponent>();

		CHECK(PickEntity(scene, { { 0, 0, 10 }, { 0, 0, -1 } }).Hit == box);
		CHECK(PickEntity(scene, { { 3, 0, 10 }, { 0, 0, -1 } }).Hit == lamp);
		box.GetComponent<TagComponent>().Active = false;
		lamp.GetComponent<TagComponent>().Active = false;
		CHECK_FALSE(PickEntity(scene, { { 0, 0, 10 }, { 0, 0, -1 } }).Hit);
		CHECK_FALSE(PickEntity(scene, { { 3, 0, 10 }, { 0, 0, -1 } }).Hit);
	}
}
