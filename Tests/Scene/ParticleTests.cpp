#include <doctest/doctest.h>

#include <Scene/Particles.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	void Run(Scene& scene, float seconds, float dt = 1.0f / 60.0f)
	{
		for (float t = 0.0f; t < seconds - 1e-4f; t += dt) Particles::Update(scene, dt);
	}

	const std::vector<Particle>& Live(Entity e) { return e.GetComponent<ParticleStateComponent>().Particles; }
}

TEST_SUITE("Particles")
{
	TEST_CASE("Emission: rate, burst, lifetime, max particles, Emit(), one-shot duration")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Emitter");
		auto& emitter = e.AddComponent<ParticleEmitterComponent>();
		emitter.Rate = 30.0f;
		emitter.Burst = 10;
		emitter.LifetimeMin = emitter.LifetimeMax = 10.0f;
		emitter.MaxParticles = 1000;

		Run(scene, 1.0f);
		CHECK(Live(e).size() == doctest::Approx(40).epsilon(0.05));   // burst + 30 / s

		// They die at the end of their life; the count settles at rate x lifetime.
		emitter.Burst = 0;
		emitter.LifetimeMin = emitter.LifetimeMax = 0.5f;
		Particles::Restart(e);
		Run(scene, 3.0f);
		CHECK(Live(e).size() == doctest::Approx(15).epsilon(0.15));
		for (const Particle& p : Live(e)) CHECK(p.Age < p.Lifetime);

		// Capped.
		emitter.MaxParticles = 5;
		Run(scene, 1.0f);
		CHECK(Live(e).size() <= 5);

		// Emit(n) at the next update, then the request is spent.
		emitter.MaxParticles = 1000;
		emitter.Rate = 0.0f;
		Particles::Restart(e);
		emitter.Emit(25);
		Particles::Update(scene, 1.0f / 60.0f);
		CHECK(Live(e).size() == 25);
		CHECK(emitter.EmitRequest == 0);

		// Not looping: emission stops after Duration.
		emitter.Rate = 100.0f;
		emitter.Loop = false;
		emitter.Duration = 0.5f;
		emitter.LifetimeMin = emitter.LifetimeMax = 0.2f;
		Particles::Restart(e);
		Run(scene, 2.0f);
		CHECK(Live(e).empty());

		// Not playing / inactive: nothing.
		emitter.Loop = true;
		emitter.Playing = false;
		Particles::Restart(e);
		Run(scene, 1.0f);
		CHECK(Live(e).empty());
		emitter.Playing = true;
		e.GetComponent<TagComponent>().Active = false;
		Run(scene, 1.0f);
		CHECK(Live(e).empty());
	}

	TEST_CASE("Motion: cone around the entity's up axis, gravity, world / local space, size and colour over life")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Fountain");
		e.GetTransform().Position = { 10, 0, 0 };
		e.GetTransform().Rotation = { 0, 0, glm::radians(-90.0f) };   // up axis turned to +X
		auto& emitter = e.AddComponent<ParticleEmitterComponent>();
		emitter.Rate = 0.0f;
		emitter.ConeAngle = 0.0f;
		emitter.SpeedMin = emitter.SpeedMax = 4.0f;
		emitter.LifetimeMin = emitter.LifetimeMax = 5.0f;
		emitter.SizeRandom = 0.0f;
		emitter.Emit(1);
		Particles::Update(scene, 0.5f);
		REQUIRE(Live(e).size() == 1);
		CHECK(Near(Live(e)[0].Velocity, { 4, 0, 0 }));                 // along the turned up axis
		Particles::Update(scene, 0.5f);
		CHECK(Near(Live(e)[0].Position, { 12, 0, 0 }, 0.01f));         // 4 m/s for 0.5 s after the spawn

		// Gravity bends them; moving the entity leaves world-space particles behind.
		emitter.Gravity = 1.0f;
		Particles::Update(scene, 0.5f);
		CHECK(Live(e)[0].Velocity.y == doctest::Approx(-9.81f * 0.5f).epsilon(0.01));
		e.GetTransform().Position.x = 50.0f;
		const glm::vec3 before = Live(e)[0].Position;
		Particles::Update(scene, 0.0f);
		CHECK(Near(Live(e)[0].Position, before));

		// Every direction stays within the cone.
		emitter.Gravity = 0.0f;
		emitter.ConeAngle = 30.0f;
		e.GetTransform().Rotation = { 0, 0, 0 };
		Particles::Restart(e);
		emitter.Emit(200);
		Particles::Update(scene, 0.01f);
		for (const Particle& p : Live(e)) CHECK(glm::normalize(p.Velocity).y >= std::cos(glm::radians(30.0f)) - 1e-3f);

		// Local space: positions are the emitter's.
		emitter.WorldSpace = false;
		Particles::Restart(e);
		emitter.Emit(1);
		Particles::Update(scene, 0.01f);
		CHECK(glm::length(Live(e)[0].Position) < 0.1f);

		// Size and colour from start to end (with a short fade-in).
		Particle p;
		p.Lifetime = 2.0f;
		p.SizeScale = 1.0f;
		emitter.SizeStart = 1.0f;
		emitter.SizeEnd = 3.0f;
		emitter.ColorStart = { 1, 0, 0, 1 };
		emitter.ColorEnd = { 0, 0, 1, 0 };
		p.Age = 1.0f;
		CHECK(Particles::SizeAt(emitter, p) == doctest::Approx(2.0f));
		CHECK(Particles::ColorAt(emitter, p).r == doctest::Approx(0.5f));
		CHECK(Particles::ColorAt(emitter, p).a == doctest::Approx(0.5f));
		p.Age = 0.05f;
		CHECK(Particles::ColorAt(emitter, p).a < 0.3f);   // fading in
	}

	TEST_CASE("Presets and saving")
	{
		ParticleEmitterComponent emitter;
		for (const char* name : Particles::PresetNames()) CHECK(Particles::ApplyPreset(emitter, name));
		CHECK_FALSE(Particles::ApplyPreset(emitter, "Nope"));
		REQUIRE(Particles::ApplyPreset(emitter, "Smoke"));
		CHECK_FALSE(emitter.Additive);

		Scene scene;
		auto& saved = scene.CreateEntity("Smoke").AddComponent<ParticleEmitterComponent>();
		saved = emitter;
		saved.Burst = 7;
		saved.WorldSpace = false;
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		const auto& copy = loaded.FindEntityByName("Smoke").GetComponent<ParticleEmitterComponent>();
		CHECK(copy.Rate == doctest::Approx(emitter.Rate));
		CHECK(copy.LifetimeMax == doctest::Approx(emitter.LifetimeMax));
		CHECK(copy.SizeEnd == doctest::Approx(emitter.SizeEnd));
		CHECK(copy.ColorStart.a == doctest::Approx(emitter.ColorStart.a));
		CHECK(copy.Burst == 7);
		CHECK_FALSE(copy.WorldSpace);
		CHECK_FALSE(copy.Additive);
		CHECK_FALSE(loaded.FindEntityByName("Smoke").HasComponent<ParticleStateComponent>());   // live particles are not saved
	}
}
