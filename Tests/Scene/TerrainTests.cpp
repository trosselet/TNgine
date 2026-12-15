#include <doctest/doctest.h>

#include <cmath>

#include <Scene/Foliage.h>
#include <Scene/Physics.h>
#include <Scene/ScenePicking.h>
#include <Scene/Scene.h>
#include <Scene/SceneSerializer.h>
#include <Scene/Terrain.h>
#include <Scene/Water.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	// A 40 m terrain: flat on the -X half, a ramp up along +X (rising 1 m per 2 m), heights 0..10 m.
	Entity MakeRamp(Scene& scene, uint32 resolution = 81)
	{
		Entity e = scene.CreateEntity("Terrain");
		auto& t = e.AddComponent<TerrainComponent>();
		t.Size = 40.0f;
		t.Resolution = resolution;
		t.Height = 10.0f;
		Terrain::EnsureHeights(t);
		const float spacing = Terrain::Spacing(t);
		for (uint32 z = 0; z < resolution; ++z)
		{
			for (uint32 x = 0; x < resolution; ++x)
			{
				const float px = -20.0f + float(x) * spacing;
				t.Heights[size_t(z) * resolution + x] = std::max(px, 0.0f) * 0.5f / t.Height;
			}
		}
		++t.Version;
		e.AddComponent<MeshRendererComponent>();
		return e;
	}
}

TEST_SUITE("Terrain")
{
	TEST_CASE("Sampling follows the mesh's triangles; the mesh is rebuilt when the heights change")
	{
		Scene scene;
		Entity e = MakeRamp(scene);
		auto& t = e.GetComponent<TerrainComponent>();
		float h;
		glm::vec3 n;
		REQUIRE(Terrain::Sample(t, -10.0f, 3.0f, h, n));
		CHECK(h == doctest::Approx(0.0f));
		CHECK(Near(n, { 0, 1, 0 }));
		REQUIRE(Terrain::Sample(t, 10.0f, -7.3f, h, n));
		CHECK(h == doctest::Approx(5.0f).epsilon(0.01));
		CHECK(Near(n, glm::normalize(glm::vec3(-0.5f, 1.0f, 0.0f)), 1e-3f));
		CHECK_FALSE(Terrain::Sample(t, 25.0f, 0.0f, h, n));   // outside

		// Mesh: one vertex per height, two triangles per cell, rebuilt after an edit.
		Terrain::UpdateMeshes(scene, nullptr);
		const auto& renderer = e.GetComponent<MeshRendererComponent>();
		REQUIRE(renderer.MeshAsset);
		CHECK(renderer.MeshAsset->GetIndexCount() == 80u * 80u * 6u);
		CHECK(renderer.MeshAsset->GetBoundsMax().y == doctest::Approx(10.0f));
		const Mesh* before = renderer.MeshAsset.get();
		Terrain::UpdateMeshes(scene, nullptr);
		CHECK(renderer.MeshAsset.get() == before);   // unchanged: kept
		Terrain::Sculpt(t, { -10.0f, 0.0f }, 3.0f, 4.0f, Terrain::Brush::Raise, 0.5f);
		Terrain::UpdateMeshes(scene, nullptr);
		// Sculpted: the same mesh, only the touched rows rebuilt, exactly as a full rebuild would be.
		CHECK(renderer.MeshAsset.get() == before);
		const MeshData full = Terrain::BuildMesh(t);
		const auto& updated = renderer.MeshAsset->GetCpuVertices();
		REQUIRE(updated.size() == full.Vertices.size());
		float worst = 0.0f;
		for (size_t i = 0; i < updated.size(); ++i)
		{
			worst = std::max(worst, glm::length(updated[i].Position - full.Vertices[i].Position));
			worst = std::max(worst, glm::length(updated[i].Normal - full.Vertices[i].Normal));
		}
		CHECK(worst < 1e-6f);
		REQUIRE(Terrain::Sample(t, -10.0f, 0.0f, h, n));
		CHECK(h == doctest::Approx(2.0f).epsilon(0.05));   // 4 m/s for half a second at the centre
		// A new size: rebuilt whole.
		t.Size = 50.0f;
		++t.Version;
		Terrain::UpdateMeshes(scene, nullptr);
		CHECK(renderer.MeshAsset.get() != before);
	}

	TEST_CASE("Brushes: raise, lower, smooth, flatten; resizing keeps the shape")
	{
		TerrainComponent t;
		t.Size = 20.0f;
		t.Resolution = 41;
		t.Height = 10.0f;
		Terrain::EnsureHeights(t);
		Terrain::Sculpt(t, { 0, 0 }, 4.0f, 10.0f, Terrain::Brush::Raise, 0.5f);
		float h, edge;
		glm::vec3 n;
		Terrain::Sample(t, 0, 0, h, n);
		Terrain::Sample(t, 3.5f, 0, edge, n);
		CHECK(h == doctest::Approx(5.0f).epsilon(0.01));
		CHECK(edge < 0.5f);          // soft edge
		Terrain::Sample(t, 6.0f, 0, edge, n);
		CHECK(edge == 0.0f);         // outside the brush: untouched

		Terrain::Sculpt(t, { 0, 0 }, 4.0f, 2.0f, Terrain::Brush::Lower, 0.5f);
		Terrain::Sample(t, 0, 0, h, n);
		CHECK(h == doctest::Approx(4.0f).epsilon(0.01));

		for (int i = 0; i < 30; ++i) Terrain::Sculpt(t, { 0, 0 }, 6.0f, 10.0f, Terrain::Brush::Smooth, 0.1f);
		float smoothed;
		Terrain::Sample(t, 0, 0, smoothed, n);
		CHECK(smoothed < h);         // the peak spread out
		CHECK(smoothed > 0.5f);

		for (int i = 0; i < 60; ++i) Terrain::Sculpt(t, { 0, 0 }, 8.0f, 10.0f, Terrain::Brush::Flatten, 0.1f, 1.0f);
		Terrain::Sample(t, 0, 0, h, n);
		CHECK(h == doctest::Approx(1.0f).epsilon(0.02));

		Terrain::Sculpt(t, { 5, 5 }, 3.0f, 8.0f, Terrain::Brush::Raise, 0.5f);
		float peak;
		Terrain::Sample(t, 5, 5, peak, n);
		Terrain::Resize(t, 81);
		CHECK(t.Heights.size() == 81u * 81u);
		float resized;
		Terrain::Sample(t, 5, 5, resized, n);
		CHECK(resized == doctest::Approx(peak).epsilon(0.02));
	}

	TEST_CASE("Raycasts hit the terrain where its surface is")
	{
		Scene scene;
		Entity e = MakeRamp(scene);
		e.GetTransform().Position = { 100, 0, 0 };
		Physics::RaycastHit hit;
		REQUIRE(Physics::Raycast(scene, { 110, 50, 2 }, { 0, -1, 0 }, 100.0f, hit));
		CHECK(hit.Hit == e);
		CHECK(hit.Point.y == doctest::Approx(5.0f).epsilon(0.01));
		CHECK(Near(hit.Normal, glm::normalize(glm::vec3(-0.5f, 1.0f, 0.0f)), 1e-3f));
		// Slanted, from the side, onto the slope.
		REQUIRE(Physics::Raycast(scene, { 90, 3, 0 }, { 1, 0, 0 }, 100.0f, hit));
		CHECK(hit.Point.x == doctest::Approx(106.0f).epsilon(0.01));   // the ramp reaches 3 m at x = 6
		CHECK_FALSE(Physics::Raycast(scene, { 90, 30, 0 }, { 1, 0, 0 }, 100.0f, hit));   // over it

		// Clicking in the editor picks its surface, not its box: the sky over the flat half is empty.
		Terrain::UpdateMeshes(scene, nullptr);
		Ray down{ { 110, 50, 2 }, { 0, -1, 0 } };
		CHECK(PickEntity(scene, down).Hit == e);
		Ray over{ { 85, 9, 0 }, glm::normalize(glm::vec3(1, 0.05f, 0)) };   // through the box, above the ground
		CHECK_FALSE(PickEntity(scene, over).Hit);
	}

	TEST_CASE("Bodies rest on it and roll down it; characters walk on it")
	{
		Scene scene;
		MakeRamp(scene);
		Entity crate = scene.CreateEntity("Crate");
		crate.GetTransform().Position = { -10, 2, 0 };
		crate.AddComponent<BoxColliderComponent>();
		crate.AddComponent<RigidbodyComponent>();
		Entity ball = scene.CreateEntity("Ball");
		ball.GetTransform().Position = { 12, 8, 0 };
		ball.AddComponent<SphereColliderComponent>();
		ball.AddComponent<RigidbodyComponent>();
		Physics::PhysicsWorld world;
		for (int i = 0; i < 60 * 4; ++i) world.StepOnce(scene);
		CHECK(crate.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.02));   // resting on the flat part
		CHECK(std::abs(crate.GetTransform().Position.x + 10.0f) < 0.05f);
		CHECK(ball.GetTransform().Position.x < 5.0f);      // rolled down the ramp
		CHECK(ball.GetTransform().Position.y > 0.3f);      // and did not sink into it

		Entity hero = scene.CreateEntity("Hero");
		hero.GetTransform().Position = { -2, 1, 5 };
		hero.AddComponent<CharacterControllerComponent>().SlopeLimit = 40.0f;   // the ramp is 26.6 degrees
		float vertical = 0.0f;
		for (int i = 0; i < 60 * 3; ++i)
		{
			vertical = hero.GetComponent<CharacterControllerComponent>().Grounded ? -1.0f : vertical - 9.81f / 60.0f;
			Physics::MoveCharacter(scene, hero, glm::vec3(3.0f, vertical, 0.0f) / 60.0f);
		}
		const glm::vec3 p = hero.GetTransform().Position;
		CHECK(p.x > 4.0f);                                   // walked up the ramp
		CHECK(p.y == doctest::Approx(p.x * 0.5f).epsilon(0.08));   // feet on the slope
		CHECK(hero.GetComponent<CharacterControllerComponent>().Grounded);
	}

	TEST_CASE("Terrains save and load (settings and heights)")
	{
		Scene scene;
		Entity e = MakeRamp(scene, 33);
		auto& t = e.GetComponent<TerrainComponent>();
		t.TextureTiling = 6.0f;
		t.Collides = false;
		const SceneSerializer::Json data = SceneSerializer::Save(scene, {});
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, data, {}));
		Entity copy = loaded.FindEntityByName("Terrain");
		REQUIRE(copy);
		const auto& c = copy.GetComponent<TerrainComponent>();
		CHECK(c.Size == doctest::Approx(40.0f));
		CHECK(c.Resolution == 33u);
		CHECK(c.TextureTiling == doctest::Approx(6.0f));
		CHECK_FALSE(c.Collides);
		REQUIRE(c.Heights.size() == t.Heights.size());
		float worst = 0.0f;
		for (size_t i = 0; i < c.Heights.size(); ++i) worst = std::max(worst, std::abs(c.Heights[i] - t.Heights[i]));
		CHECK(worst * t.Height < 0.001f);   // under a millimetre
	}

	TEST_CASE("Painted layers: brush, erasing, slopes, what is underfoot, resizing, removing, saving")
	{
		Scene scene;
		Entity e = MakeRamp(scene, 41);
		auto& t = e.GetComponent<TerrainComponent>();
		t.Layers.resize(2);
		t.Layers[0].Name = "Rock";
		t.Layers[0].Color = { 0.4f, 0.3f, 0.2f };
		t.Layers[1].Name = "Sand";
		t.Layers[1].Tiling = 2.5f;

		CHECK(Terrain::LayerAt(t, -10, 0) == -1);          // the base
		for (int i = 0; i < 60; ++i) Terrain::Paint(t, { -10, 0 }, 4.0f, 5.0f, 1, 1.0f / 60.0f);
		CHECK(Terrain::LayerAt(t, -10, 0) == 1);
		CHECK(Terrain::LayerAt(t, -10, 8) == -1);          // outside the brush
		for (int i = 0; i < 60; ++i) Terrain::Paint(t, { -10, 0 }, 4.0f, 5.0f, 0, 1.0f / 60.0f);
		CHECK(Terrain::LayerAt(t, -10, 0) == 0);           // painted over
		for (const glm::vec4& w : t.Paint)
		{
			REQUIRE(glm::all(glm::greaterThanEqual(w, glm::vec4(0.0f))));
			REQUIRE(w.x + w.y + w.z + w.w < 1.001f);
		}
		for (int i = 0; i < 120; ++i) Terrain::Paint(t, { -10, 0 }, 4.0f, 5.0f, -1, 1.0f / 60.0f);
		CHECK(Terrain::LayerAt(t, -10, 0) == -1);          // erased
		Terrain::Paint(t, { 0, 0 }, 4.0f, 5.0f, 3, 0.1f);  // no such layer: nothing
		CHECK(Terrain::LayerAt(t, 0, 0) == -1);

		// The ramp is 26.6 degrees: rock on it, the flat half stays.
		Terrain::PaintSlopes(t, 0, 15.0f);
		CHECK(Terrain::LayerAt(t, 10, 3) == 0);
		CHECK(Terrain::LayerAt(t, 19.9f, 3) == 0);         // up to the border
		CHECK(Terrain::LayerAt(t, -10, 3) == -1);

		for (int i = 0; i < 60; ++i) Terrain::Paint(t, { -10, 0 }, 4.0f, 5.0f, 1, 1.0f / 60.0f);
		Terrain::Resize(t, 81);
		CHECK(Terrain::LayerAt(t, 10, 3) == 0);            // resampled with the heights
		CHECK(Terrain::LayerAt(t, -10, 0) == 1);

		const SceneSerializer::Json data = SceneSerializer::Save(scene, {});
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, data, {}));
		const auto& c = loaded.FindEntityByName("Terrain").GetComponent<TerrainComponent>();
		REQUIRE(c.Layers.size() == 2);
		CHECK(c.Layers[0].Name == "Rock");
		CHECK(Near(c.Layers[0].Color, { 0.4f, 0.3f, 0.2f }));
		CHECK(c.Layers[1].Tiling == doctest::Approx(2.5f));
		REQUIRE(c.Paint.size() == t.Paint.size());
		float worst = 0.0f;
		for (size_t i = 0; i < c.Paint.size(); ++i) worst = std::max(worst, glm::length(c.Paint[i] - t.Paint[i]));
		CHECK(worst < 0.01f);

		Terrain::RemoveLayer(t, 0);                        // the sand becomes the first
		CHECK(t.Layers.size() == 1);
		CHECK(Terrain::LayerAt(t, 10, 3) == -1);
		CHECK(Terrain::LayerAt(t, -10, 0) == 0);
	}

	TEST_CASE("Foliage: on the ground, where it should grow, as dense as asked, always the same; saved")
	{
		Scene scene;
		Entity e = MakeRamp(scene);   // 40 x 40 m; flat for x < 0, 26.6 degrees for x > 0
		auto& t = e.GetComponent<TerrainComponent>();
		t.Layers.resize(1);
		FoliageComponent::Type type;
		type.Density = 100.0f;
		type.MaxSlope = 90.0f;
		type.MinScale = 0.5f;
		type.MaxScale = 2.0f;

		const Foliage::Result all = Foliage::Generate(t, type);
		CHECK(all.Instances.size() > 1500);          // 1600 square metres at 1 per square metre
		CHECK(all.Instances.size() < 1650);
		size_t counted = 0;
		for (const Foliage::Chunk& chunk : all.Chunks)
		{
			CHECK(chunk.First == counted);           // one after the other, nothing left out
			counted += chunk.Count;
			for (uint32 i = chunk.First; i < chunk.First + chunk.Count; ++i)
			{
				const glm::vec3 p(all.Instances[i].Model[3]);
				float h;
				glm::vec3 n;
				REQUIRE(Terrain::Sample(t, p.x, p.z, h, n));
				REQUIRE(p.y == doctest::Approx(h));
				const float scale = glm::length(glm::vec3(all.Instances[i].Model[1]));
				REQUIRE(scale > 0.499f);
				REQUIRE(scale < 2.001f);
				REQUIRE(glm::length(p - chunk.Center) < chunk.Radius);
			}
		}
		CHECK(counted == all.Instances.size());

		// The same again; another seed: elsewhere.
		const Foliage::Result again = Foliage::Generate(t, type);
		REQUIRE(again.Instances.size() == all.Instances.size());
		CHECK(again.Instances[7].Model == all.Instances[7].Model);
		const uint64 key = Foliage::Key(t, type);
		CHECK(Foliage::Key(t, type) == key);
		type.Seed = 2;
		CHECK(Foliage::Key(t, type) != key);
		CHECK(Foliage::Generate(t, type).Instances[7].Model != all.Instances[7].Model);

		// Not on the ramp when it is too steep.
		type.MaxSlope = 20.0f;
		const Foliage::Result flat = Foliage::Generate(t, type);
		CHECK(flat.Instances.size() > 700);
		for (const Foliage::Instance& i : flat.Instances) REQUIRE(i.Model[3].x < 0.5f);

		// Only on a painted layer, or only off it.
		for (int i = 0; i < 100; ++i) Terrain::Paint(t, { -10, 0 }, 5.0f, 10.0f, 0, 1.0f / 60.0f);
		type.Ground = 0;
		const Foliage::Result painted = Foliage::Generate(t, type);
		CHECK(painted.Instances.size() > 40);
		for (const Foliage::Instance& i : painted.Instances) REQUIRE(glm::length(glm::vec2(i.Model[3].x + 10.0f, i.Model[3].z)) < 5.5f);
		type.Ground = FoliageComponent::BaseGround;
		for (const Foliage::Instance& i : Foliage::Generate(t, type).Instances) REQUIRE(glm::length(glm::vec2(i.Model[3].x + 10.0f, i.Model[3].z)) > 2.0f);

		auto& foliage = e.AddComponent<FoliageComponent>();
		type.Name = "Reeds";
		type.CastShadows = true;
		foliage.Types.push_back(type);
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, {}), {}));
		const auto& copy = loaded.FindEntityByName("Terrain").GetComponent<FoliageComponent>();
		REQUIRE(copy.Types.size() == 1);
		CHECK(copy.Types[0].Name == "Reeds");
		CHECK(copy.Types[0].Density == doctest::Approx(100.0f));
		CHECK(copy.Types[0].MaxSlope == doctest::Approx(20.0f));
		CHECK(copy.Types[0].Seed == 2u);
		CHECK(copy.Types[0].CastShadows);
	}

	TEST_CASE("Solid foliage: raycasts, characters and bodies stop at trunks")
	{
		Scene scene;
		Entity e = MakeRamp(scene);
		e.GetTransform().Position = { 200, 3, -50 };      // not at the origin, and turned
		e.GetTransform().Rotation = { 0, 0.7f, 0 };
		auto& t = e.GetComponent<TerrainComponent>();
		FoliageComponent::Type trunk;
		trunk.Density = 8.0f;
		trunk.MinScale = trunk.MaxScale = 1.0f;
		trunk.CollisionRadius = 0.3f;
		trunk.CollisionHeight = 3.0f;
		e.AddComponent<FoliageComponent>().Types.push_back(trunk);
		const FoliageColliders* plants = Foliage::GetColliders(t, e.GetComponent<FoliageComponent>());
		REQUIRE(plants);
		REQUIRE(plants->Capsules.size() > 80);
		CHECK(Foliage::GetColliders(t, e.GetComponent<FoliageComponent>()) == plants);   // kept

		// Rays across the field: the grid walk finds what testing every trunk finds.
		const glm::mat4 world = scene.GetWorldMatrix(e);
		const glm::mat3 axes(world);
		int hits = 0;
		for (int i = 0; i < 300; ++i)
		{
			const float a = static_cast<float>(i) * 2.4f;
			const glm::vec3 from = glm::vec3(world * glm::vec4(std::cos(a) * 30.0f, 1.5f, std::sin(a) * 30.0f, 1.0f));
			const glm::vec3 to = glm::vec3(world * glm::vec4(std::cos(a * 1.7f) * 12.0f - 8.0f, 1.2f, std::sin(a * 1.7f) * 12.0f, 1.0f));
			const glm::vec3 direction = glm::normalize(to - from);
			float best = 70.0f;
			glm::vec3 normal;
			bool expected = false;
			for (const FoliageColliders::Capsule& c : plants->Capsules)
			{
				Physics::Shape s;
				s.Type = Physics::Shape::Kind::Capsule;
				s.Radius = c.Radius;
				s.Axes = axes;
				s.Center = glm::vec3(world * glm::vec4((c.A + c.B) * 0.5f, 1.0f));
				s.HalfSegment = glm::length(c.B - c.A) * 0.5f;
				float d;
				if (Physics::RaycastShape(s, from, direction, best, d, normal)) { best = d; expected = true; }
			}
			for (const Physics::Shape& shape : Physics::GetShapes(scene, e))
			{
				if (shape.Type != Physics::Shape::Kind::Foliage) continue;
				float d = 0.0f;
				const bool hit = Physics::RaycastShape(shape, from, direction, 70.0f, d, normal);
				REQUIRE(hit == expected);
				if (hit) { ++hits; REQUIRE(d == doctest::Approx(best).epsilon(0.001)); }
			}
		}
		CHECK(hits > 100);

		// A trunk on the flat part with room around it.
		const FoliageColliders::Capsule* tree = nullptr;
		for (const auto& c : plants->Capsules)
		{
			if (c.A.x > -3.0f || c.A.x < -15.0f || std::abs(c.A.z) > 14.0f) continue;
			bool alone = true;
			for (const auto& o : plants->Capsules) if (&o != &c && glm::length(o.A - c.A) < 2.2f) alone = false;
			if (alone) { tree = &c; break; }
		}
		REQUIRE(tree);
		const glm::vec3 foot = glm::vec3(world * glm::vec4(tree->A.x, 0.0f, tree->A.z, 1.0f));
		// A ball rolled straight at it bounces back, a character walking into it stops.
		Entity ball = scene.CreateEntity("Ball");
		ball.GetTransform().Position = foot + glm::vec3(1.9f, 0.25f, 0.0f);
		ball.GetTransform().Scale = glm::vec3(0.5f);
		ball.AddComponent<SphereColliderComponent>();
		ball.AddComponent<RigidbodyComponent>().Velocity = { -6, 0, 0 };
		Entity crate = scene.CreateEntity("Crate");   // resting on the ground against the trunk
		crate.GetTransform().Position = foot + glm::vec3(0.0f, 0.25f, 0.56f);
		crate.GetTransform().Scale = glm::vec3(0.5f);
		crate.AddComponent<BoxColliderComponent>();
		crate.AddComponent<RigidbodyComponent>();
		Physics::PhysicsWorld physics;
		float closest = 1e9f;
		for (int i = 0; i < 180; ++i)
		{
			physics.StepOnce(scene);
			const glm::vec3 d = ball.GetTransform().Position - foot;
			closest = std::min(closest, glm::length(glm::vec2(d.x, d.z)));
		}
		CHECK(closest > 0.45f);                                       // trunk 0.3 + ball 0.25, less a step of its travel (0.1) at most
		CHECK(closest < 0.62f);                                       // and it did get there
		const glm::vec3 rest = crate.GetTransform().Position - foot;
		CHECK(glm::length(rest - glm::vec3(0.0f, 0.25f, 0.56f)) < 0.05f);   // not dragged around by the two contacts

		Entity hero = scene.CreateEntity("Hero");
		hero.AddComponent<CharacterControllerComponent>();
		hero.GetTransform().Position = foot + glm::vec3(0.0f, 0.05f, -1.8f);
		for (int i = 0; i < 90; ++i) Physics::MoveCharacter(scene, hero, glm::vec3(0.0f, -0.02f, 3.0f / 60.0f));
		const glm::vec3 d = hero.GetTransform().Position - foot;
		CHECK(glm::length(glm::vec2(d.x, d.z)) > 0.68f);              // 0.3 + 0.4
	}
}

TEST_SUITE("Water")
{
	TEST_CASE("Bodies float at their level whatever their mass, sink when told, right themselves; saved")
	{
		Scene scene;
		Entity lake = scene.CreateEntity("Lake");
		lake.GetTransform().Position = { 50, 4, -20 };
		lake.GetTransform().Rotation = { 0, 0.6f, 0 };
		auto& water = lake.AddComponent<WaterComponent>();
		water.Size = { 30, 12 };
		water.WaveHeight = 0.0f;
		water.Buoyancy = 2.0f;                       // half under

		auto crate = [&](float x, float mass, float buoyancy = 1.0f)
		{
			Entity e = scene.CreateEntity("Crate");
			e.GetTransform().Position = { 50 + x, 6, -20 };
			e.AddComponent<BoxColliderComponent>();
			auto& body = e.AddComponent<RigidbodyComponent>();
			body.Mass = mass;
			body.Buoyancy = buoyancy;
			return e;
		};
		Entity light = crate(-5, 0.5f), heavy = crate(0, 500.0f), stone = crate(5, 1.0f, 0.0f), outside = crate(20, 1.0f);
		Entity ball = scene.CreateEntity("Ball");
		ball.GetTransform().Position = { 47.5f, 7, -20 };
		ball.AddComponent<SphereColliderComponent>();
		ball.AddComponent<RigidbodyComponent>();
		Entity plank = scene.CreateEntity("Plank");   // dropped on its edge: ends up flat
		plank.GetTransform().Position = { 52.5f, 6, -20 };
		plank.GetTransform().Rotation = { 0, 0, 1.2f };
		plank.GetTransform().Scale = { 2.0f, 0.3f, 1.0f };
		plank.AddComponent<BoxColliderComponent>();
		plank.AddComponent<RigidbodyComponent>();

		Physics::PhysicsWorld world;
		for (int i = 0; i < 60 * 12; ++i) world.StepOnce(scene);
		CHECK(light.GetTransform().Position.y == doctest::Approx(4.0f).epsilon(0.02));
		CHECK(heavy.GetTransform().Position.y == doctest::Approx(4.0f).epsilon(0.02));
		CHECK(ball.GetTransform().Position.y == doctest::Approx(4.0f).epsilon(0.02));
		CHECK(stone.GetTransform().Position.y < -5.0f);
		CHECK(outside.GetTransform().Position.y < -50.0f);   // falls beside it, undragged
		const glm::mat4 flat = scene.GetWorldMatrix(plank);
		CHECK(std::abs(glm::normalize(glm::vec3(flat[1])).y) > 0.98f);

		// Turned with its entity: 10 m along its own X is inside, along its own Z is not.
		CHECK(Water::DepthAt(scene, glm::vec3(50, 3, -20) + glm::vec3(std::cos(0.6f), 0, -std::sin(0.6f)) * 10.0f) == doctest::Approx(1.0f));
		CHECK(Water::DepthAt(scene, glm::vec3(50, 3, -20) + glm::vec3(std::sin(0.6f), 0, std::cos(0.6f)) * 10.0f) < 0.0f);

		water.WaveHeight = 0.4f;
		water.Clarity = 3.5f;
		float lowest = 1e9f, highest = -1e9f;
		for (int i = 0; i < 400; ++i)
		{
			const float fi = static_cast<float>(i);
			const float h = Water::Wave(water, fi * 0.37f, fi * 0.11f, fi * 0.05f);
			lowest = std::min(lowest, h);
			highest = std::max(highest, h);
		}
		CHECK(highest <= 0.4f);
		CHECK(highest > 0.15f);
		CHECK(lowest >= -0.4f);
		// Rocked by waves, a floating body does not fall asleep and freeze; it stays near the surface.
		for (int i = 0; i < 60 * 5; ++i) { scene.AdvanceTime(1.0f / 60.0f); world.StepOnce(scene); }
		CHECK_FALSE(world.IsSleeping(light));
		CHECK(std::abs(light.GetTransform().Position.y - 4.0f) < 0.6f);

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, {}), {}));
		const auto& copy = loaded.FindEntityByName("Lake").GetComponent<WaterComponent>();
		CHECK(copy.Size.x == doctest::Approx(30.0f));
		CHECK(copy.Size.y == doctest::Approx(12.0f));
		CHECK(copy.WaveHeight == doctest::Approx(0.4f));
		CHECK(copy.Clarity == doctest::Approx(3.5f));
	}
}
