#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/TransformGizmo.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	// Ray from the camera through a world point (what the mouse would give over that point).
	Ray RayTo(const glm::vec3& camera, const glm::vec3& target) { return { camera, glm::normalize(target - camera) }; }

	// Press on `from`, drag to `to`, release: like a user would.
	void Drag(TransformGizmo& gizmo, Scene& scene, Entity e, const glm::vec3& camera, const glm::vec3& from, const glm::vec3& to)
	{
		gizmo.Update(scene, e, RayTo(camera, from), camera, false);   // hover
		gizmo.Update(scene, e, RayTo(camera, from), camera, true);    // press
		gizmo.Update(scene, e, RayTo(camera, to), camera, true);      // drag
		gizmo.Update(scene, e, RayTo(camera, to), camera, false);     // release
	}
}

TEST_SUITE("Gizmo")
{
	TEST_CASE("ClosestOnLine and IntersectPlane")
	{
		float s = 0.0f, distance = 0.0f;
		REQUIRE(TransformGizmo::ClosestOnLine({ { 2, 5, 0 }, { 0, -1, 0 } }, glm::vec3(0), { 1, 0, 0 }, s, distance));
		CHECK(s == doctest::Approx(2.0f));
		CHECK(distance == doctest::Approx(0.0f));

		REQUIRE(TransformGizmo::ClosestOnLine({ { 3, 5, 1 }, { 0, -1, 0 } }, glm::vec3(0), { 1, 0, 0 }, s, distance));
		CHECK(s == doctest::Approx(3.0f));
		CHECK(distance == doctest::Approx(1.0f));

		CHECK_FALSE(TransformGizmo::ClosestOnLine({ { 0, 1, 0 }, { 1, 0, 0 } }, glm::vec3(0), { 1, 0, 0 }, s, distance));   // parallel
		CHECK_FALSE(TransformGizmo::ClosestOnLine({ { 2, 5, 0 }, { 0, 1, 0 } }, glm::vec3(0), { 1, 0, 0 }, s, distance));  // behind

		glm::vec3 hit;
		REQUIRE(TransformGizmo::IntersectPlane({ { 1, 5, 2 }, { 0, -1, 0 } }, glm::vec3(0), { 0, 1, 0 }, hit));
		CHECK(Near(hit, { 1, 0, 2 }));
		CHECK_FALSE(TransformGizmo::IntersectPlane({ { 1, 5, 2 }, { 1, 0, 0 } }, glm::vec3(0), { 0, 1, 0 }, hit));
	}

	TEST_CASE("Hovering a handle owns the mouse, empty space doesn't")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Box");
		TransformGizmo gizmo;
		const glm::vec3 camera(0, 0, 10);   // handle length = 10 * 0.16 = 1.6

		CHECK(gizmo.Update(scene, e, RayTo(camera, { 0.8f, 0, 0 }), camera, false));
		CHECK(gizmo.GetHoveredAxis() == 0);
		CHECK(gizmo.Update(scene, e, RayTo(camera, { 0, 1.0f, 0 }), camera, false));
		CHECK(gizmo.GetHoveredAxis() == 1);
		CHECK_FALSE(gizmo.Update(scene, e, RayTo(camera, { 3.0f, 3.0f, 0 }), camera, false));
		CHECK(gizmo.GetHoveredAxis() == -1);

		CHECK_FALSE(gizmo.Update(scene, {}, RayTo(camera, { 0.8f, 0, 0 }), camera, false));   // nothing selected
	}

	TEST_CASE("Translate along X, with and without snapping")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Box");
		TransformGizmo gizmo;
		const glm::vec3 camera(0, 0, 10);

		Drag(gizmo, scene, e, camera, { 0.8f, 0, 0 }, { 2.8f, 0, 0 });
		CHECK(Near(e.GetTransform().Position, { 2.0f, 0.0f, 0.0f }, 1e-3f));
		CHECK_FALSE(gizmo.IsDragging());

		gizmo.SnapTranslate = 0.5f;
		e.GetTransform().Position = glm::vec3(0.0f);
		Drag(gizmo, scene, e, camera, { 0.8f, 0, 0 }, { 2.1f, 0, 0 });   // +1.3 -> snapped to 1.5
		CHECK(e.GetTransform().Position.x == doctest::Approx(1.5f).epsilon(1e-3));
	}

	TEST_CASE("Translate a child: the world move is written as local values")
	{
		Scene scene;
		Entity parent = scene.CreateEntity("Parent");
		parent.GetTransform().Position = { 5.0f, 0.0f, 0.0f };
		parent.GetTransform().Scale = glm::vec3(2.0f);
		Entity child = scene.CreateEntity("Child", parent);

		TransformGizmo gizmo;
		const glm::vec3 camera(5, 0, 10);
		Drag(gizmo, scene, child, camera, { 5.8f, 0, 0 }, { 6.8f, 0, 0 });   // +1 in the world

		CHECK(Near(scene.GetWorldPosition(child), { 6.0f, 0.0f, 0.0f }, 1e-3f));
		CHECK(child.GetTransform().Position.x == doctest::Approx(0.5f).epsilon(1e-3));   // parent scale 2
	}

	TEST_CASE("Rotate around Y by dragging along the ring")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Box");
		TransformGizmo gizmo;
		gizmo.Mode = GizmoMode::Rotate;
		const glm::vec3 camera(0, 10, 0.001f);   // looking down at the XZ plane

		// Ring radius = 1.6: grab it at +X, move a quarter turn to -Z.
		Drag(gizmo, scene, e, camera, { 1.6f, 0, 0 }, { 0, 0, -1.6f });

		const glm::vec3 turnedX = e.GetTransform().GetRotationQuat() * glm::vec3(1, 0, 0);
		CHECK(Near(turnedX, { 0.0f, 0.0f, -1.0f }, 1e-3f));
		CHECK(Near(e.GetTransform().Position, glm::vec3(0.0f)));
	}

	TEST_CASE("Scale along the entity's own X axis")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Box");
		TransformGizmo gizmo;
		gizmo.Mode = GizmoMode::Scale;
		const glm::vec3 camera(0, 0, 10);

		Drag(gizmo, scene, e, camera, { 0.8f, 0, 0 }, { 1.6f, 0, 0 });
		CHECK(e.GetTransform().Scale.x == doctest::Approx(2.0f).epsilon(1e-3));
		CHECK(e.GetTransform().Scale.y == doctest::Approx(1.0f));

		// Never collapses to zero or flips negative.
		Drag(gizmo, scene, e, camera, { 0.8f, 0, 0 }, { -3.0f, 0, 0 });
		CHECK(e.GetTransform().Scale.x > 0.0f);
	}

	TEST_CASE("Local space: move along the entity's own X axis")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Box");
		e.GetTransform().Rotation = { 0.0f, glm::radians(90.0f), 0.0f };   // local X points to world -Z
		TransformGizmo gizmo;
		gizmo.LocalSpace = true;
		const glm::vec3 camera(10, 10, 0);   // looking from the side: the -Z handle is visible

		// The X handle now lies along world -Z (length 0.16 x distance).
		const float length = glm::length(camera) * gizmo.ScreenSize;
		Drag(gizmo, scene, e, camera, { 0, 0, -length * 0.5f }, { 0, 0, -length * 0.5f - 2.0f });
		CHECK(Near(e.GetTransform().Position, { 0.0f, 0.0f, -2.0f }, 1e-2f));

		// World space: the same handle is world X again.
		gizmo.LocalSpace = false;
		e.GetTransform().Position = glm::vec3(0.0f);
		const glm::vec3 front(0, 0, 10);
		Drag(gizmo, scene, e, front, { 0.8f, 0, 0 }, { 2.8f, 0, 0 });
		CHECK(Near(e.GetTransform().Position, { 2.0f, 0.0f, 0.0f }, 1e-2f));
	}

	TEST_CASE("Group gizmo at the centre: a hidden pivot's change moves and turns the selection")
	{
		// What the editor does with several entities selected (Center mode): the gizmo drives a
		// pivot at their average position, in a scene of its own; the pivot's world change is
		// applied to each selected entity.
		Scene scene;
		Entity a = scene.CreateEntity("A");
		Entity b = scene.CreateEntity("B");
		a.GetTransform().Position = { 10.0f, 0.0f, 0.0f };
		b.GetTransform().Position = { -10.0f, 0.0f, 0.0f };

		Scene pivotScene;
		Entity pivot = pivotScene.CreateEntity("Pivot");
		pivot.GetTransform().Position = (scene.GetWorldPosition(a) + scene.GetWorldPosition(b)) * 0.5f;
		CHECK(Near(pivot.GetTransform().Position, { 0.0f, 0.0f, 0.0f }));   // x = 10 and x = -10 -> 0

		auto applyChange = [&](const glm::mat4& before, const glm::mat4& after)
		{
			const glm::mat4 change = after * glm::inverse(before);
			for (Entity e : { a, b })
			{
				e.GetTransform().Position = glm::vec3(change * scene.GetWorldMatrix(e)[3]);
			}
		};

		// Move: drag the X arrow by +2.
		TransformGizmo gizmo;
		const glm::vec3 camera(0, 0, 10);
		glm::mat4 before = pivotScene.GetWorldMatrix(pivot);
		Drag(gizmo, pivotScene, pivot, camera, { 0.8f, 0, 0 }, { 2.8f, 0, 0 });
		applyChange(before, pivotScene.GetWorldMatrix(pivot));
		CHECK(Near(a.GetTransform().Position, { 12.0f, 0.0f, 0.0f }, 1e-2f));
		CHECK(Near(b.GetTransform().Position, { -8.0f, 0.0f, 0.0f }, 1e-2f));

		// Turn: half a turn around the centre swaps them (as a group, around (2, 0, 0)).
		before = pivotScene.GetWorldMatrix(pivot);
		const glm::mat4 turned = glm::translate(glm::mat4(1.0f), glm::vec3(2, 0, 0)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1.0f), glm::vec3(-2, 0, 0)) * before;
		applyChange(before, turned);
		CHECK(Near(a.GetTransform().Position, { -8.0f, 0.0f, 0.0f }, 1e-3f));
		CHECK(Near(b.GetTransform().Position, { 12.0f, 0.0f, 0.0f }, 1e-3f));
	}
}
