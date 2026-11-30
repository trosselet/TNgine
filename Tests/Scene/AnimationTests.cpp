#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/Animation.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	AnimationComponent Lift()
	{
		AnimationComponent a;
		a.Smooth = false;
		TransformComponent t;
		Animation::AddKey(a, 0.0f, t);
		t.Position = { 0, 4, 0 };
		t.Rotation = { 0, glm::half_pi<float>(), 0 };
		t.Scale = { 2, 2, 2 };
		Animation::AddKey(a, 2.0f, t);
		return a;
	}
}

TEST_SUITE("Animation")
{
	TEST_CASE("Keys: sorted, replaced at the same time, sampled in between")
	{
		AnimationComponent a = Lift();
		REQUIRE(a.Keys.size() == 2);
		CHECK(Animation::Length(a) == doctest::Approx(2.0f));

		TransformComponent out;
		REQUIRE(Animation::Sample(a, 1.0f, out));
		CHECK(Near(out.Position, { 0, 2, 0 }));
		CHECK(Near(out.Scale, { 1.5f, 1.5f, 1.5f }));
		CHECK(out.Rotation.y == doctest::Approx(glm::quarter_pi<float>()).epsilon(0.001));
		Animation::Sample(a, -1.0f, out);
		CHECK(Near(out.Position, { 0, 0, 0 }));
		Animation::Sample(a, 9.0f, out);
		CHECK(Near(out.Position, { 0, 4, 0 }));

		// Smooth: slower at the ends, the same in the middle.
		a.Smooth = true;
		Animation::Sample(a, 0.4f, out);
		CHECK(out.Position.y < 0.8f);
		Animation::Sample(a, 1.0f, out);
		CHECK(out.Position.y == doctest::Approx(2.0f));

		// A key added in the middle goes in order; one at an existing time replaces it.
		TransformComponent mid;
		mid.Position = { 5, 0, 0 };
		Animation::AddKey(a, 1.0f, mid);
		REQUIRE(a.Keys.size() == 3);
		CHECK(a.Keys[1].Time == doctest::Approx(1.0f));
		mid.Position = { 6, 0, 0 };
		Animation::AddKey(a, 1.0f, mid);
		CHECK(a.Keys.size() == 3);
		CHECK(a.Keys[1].Position.x == doctest::Approx(6.0f));

		AnimationComponent empty;
		CHECK_FALSE(Animation::Sample(empty, 0.0f, out));
	}

	TEST_CASE("Play modes: once stops at the end, loop wraps, ping-pong comes back")
	{
		AnimationComponent a = Lift();
		a.Mode = AnimationComponent::PlayMode::Loop;
		CHECK(Animation::ClipTime(a, 2.5f) == doctest::Approx(0.5f));
		a.Mode = AnimationComponent::PlayMode::PingPong;
		CHECK(Animation::ClipTime(a, 2.5f) == doctest::Approx(1.5f));
		CHECK(Animation::ClipTime(a, 4.5f) == doctest::Approx(0.5f));
		a.Mode = AnimationComponent::PlayMode::Once;
		CHECK(Animation::ClipTime(a, 2.5f) == doctest::Approx(2.0f));

		// Through the scene: Play on start, Update moves the entity, Once ends on its last key.
		Scene scene;
		Entity lift = scene.CreateEntity("Lift");
		lift.AddComponent<AnimationComponent>() = a;
		Animation::StartAll(scene);
		CHECK(lift.GetComponent<AnimationComponent>().Playing);
		for (int i = 0; i < 60; ++i) Animation::Update(scene, 1.0f / 60.0f);
		CHECK(lift.GetTransform().Position.y == doctest::Approx(2.0f).epsilon(0.02));
		for (int i = 0; i < 120; ++i) Animation::Update(scene, 1.0f / 60.0f);
		CHECK(lift.GetTransform().Position.y == doctest::Approx(4.0f));
		CHECK_FALSE(lift.GetComponent<AnimationComponent>().Playing);

		// Stopped or inactive: left alone.
		lift.GetTransform().Position.y = 10.0f;
		Animation::Update(scene, 0.5f);
		CHECK(lift.GetTransform().Position.y == doctest::Approx(10.0f));
		auto& anim = lift.GetComponent<AnimationComponent>();
		anim.Mode = AnimationComponent::PlayMode::Loop;
		anim.Play();
		lift.GetComponent<TagComponent>().Active = false;
		Animation::Update(scene, 0.5f);
		CHECK(lift.GetTransform().Position.y == doctest::Approx(10.0f));
	}

	TEST_CASE("Animations are saved (rotations in degrees in the file), runtime state is not")
	{
		Scene scene;
		Entity door = scene.CreateEntity("Door");
		auto& a = door.AddComponent<AnimationComponent>() = Lift();
		a.Mode = AnimationComponent::PlayMode::PingPong;
		a.Speed = 0.5f;
		a.PlayOnStart = false;
		a.Playing = true;
		SceneSerializerContext context;
		const auto json = SceneSerializer::Save(scene, context);
		CHECK(json["entities"][0]["components"]["Animation"]["keys"][1]["rotation"][1].get<float>() == doctest::Approx(90.0f));
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, json, context));
		const auto& copy = loaded.FindEntityByName("Door").GetComponent<AnimationComponent>();
		REQUIRE(copy.Keys.size() == 2);
		CHECK(copy.Keys[1].Rotation.y == doctest::Approx(glm::half_pi<float>()));
		CHECK(Near(copy.Keys[1].Scale, { 2, 2, 2 }));
		CHECK(copy.Mode == AnimationComponent::PlayMode::PingPong);
		CHECK(copy.Speed == doctest::Approx(0.5f));
		CHECK_FALSE(copy.PlayOnStart);
		CHECK_FALSE(copy.Playing);
		CHECK_FALSE(copy.Smooth);
	}
}
