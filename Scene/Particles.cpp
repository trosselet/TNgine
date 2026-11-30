#include "Particles.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace TNgine
{
	namespace
	{
		float Next(uint32_t& state)
		{
			// xorshift32: fast, deterministic per emitter.
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			return static_cast<float>(state & 0xFFFFFF) / static_cast<float>(0x1000000);
		}

		float Range(uint32_t& state, float a, float b) { return a + (b - a) * Next(state); }

		void Spawn(const ParticleEmitterComponent& emitter, ParticleStateComponent& state, const glm::mat4& world, int count)
		{
			const int room = std::max(emitter.MaxParticles, 0) - static_cast<int>(state.Particles.size());
			count = std::min(count, room);
			if (count <= 0) return;

			// The emitter's axes (without scale): particles leave along its up axis.
			glm::vec3 axes[3];
			for (int i = 0; i < 3; ++i)
			{
				const glm::vec3 column(world[i]);
				const float length = glm::length(column);
				axes[i] = length > 1e-6f ? column / length : glm::vec3(i == 0, i == 1, i == 2);
			}
			const glm::vec3 origin(world[3]);
			const float cosAngle = std::cos(glm::radians(std::clamp(emitter.ConeAngle, 0.0f, 180.0f)));

			for (int n = 0; n < count; ++n)
			{
				// A direction in the cone around +Y (uniform on the spherical cap).
				const float cosTheta = 1.0f - Next(state.Random) * (1.0f - cosAngle);
				const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
				const float phi = Next(state.Random) * 6.2831853f;
				const glm::vec3 local(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
				// A start point in the spawn sphere.
				glm::vec3 offset(0.0f);
				if (emitter.SpawnRadius > 0.0f)
				{
					glm::vec3 p;
					do { p = glm::vec3(Next(state.Random), Next(state.Random), Next(state.Random)) * 2.0f - 1.0f; } while (glm::dot(p, p) > 1.0f);
					offset = p * emitter.SpawnRadius;
				}

				Particle particle;
				const float speed = Range(state.Random, emitter.SpeedMin, std::max(emitter.SpeedMin, emitter.SpeedMax));
				if (emitter.WorldSpace)
				{
					particle.Position = origin + axes[0] * offset.x + axes[1] * offset.y + axes[2] * offset.z;
					particle.Velocity = (axes[0] * local.x + axes[1] * local.y + axes[2] * local.z) * speed;
				}
				else
				{
					particle.Position = offset;
					particle.Velocity = local * speed;
				}
				particle.Lifetime = std::max(0.01f, Range(state.Random, emitter.LifetimeMin, std::max(emitter.LifetimeMin, emitter.LifetimeMax)));
				particle.SizeScale = 1.0f + (Next(state.Random) * 2.0f - 1.0f) * std::clamp(emitter.SizeRandom, 0.0f, 1.0f);
				particle.Rotation = Next(state.Random) * 6.2831853f;
				particle.Spin = (Next(state.Random) * 2.0f - 1.0f) * emitter.Spin;
				state.Particles.push_back(particle);
			}
		}
	}

	namespace Particles
	{
		void Update(Scene& scene, float dt)
		{
			auto& registry = scene.GetRegistry();
			for (auto [handle, emitter] : scene.View<ParticleEmitterComponent>().each())
			{
				Entity entity = scene.Wrap(handle);
				auto& state = registry.get_or_emplace<ParticleStateComponent>(handle);
				if (!scene.IsActive(entity))
				{
					state = {};   // switched off: gone, starts again when switched on
					continue;
				}
				const glm::mat4 world = scene.GetWorldMatrix(entity);
				if (!state.Started)
				{
					state.Started = true;
					state.Random ^= static_cast<uint32_t>(entity.GetUUID()) | 1u;
					if (emitter.Playing) Spawn(emitter, state, world, emitter.Burst);
				}

				// Age, move, die.
				const glm::vec3 gravity(0.0f, -9.81f * emitter.Gravity, 0.0f);
				const float drag = 1.0f / (1.0f + std::max(emitter.Drag, 0.0f) * dt);
				for (size_t i = 0; i < state.Particles.size();)
				{
					Particle& p = state.Particles[i];
					p.Age += dt;
					if (p.Age >= p.Lifetime)
					{
						p = state.Particles.back();
						state.Particles.pop_back();
						continue;
					}
					p.Velocity = (p.Velocity + gravity * dt) * drag;
					p.Position += p.Velocity * dt;
					p.Rotation += p.Spin * dt;
					++i;
				}

				// Emit.
				state.Time += dt;
				const bool emitting = emitter.Playing && (emitter.Loop || state.Time <= emitter.Duration);
				if (emitting && emitter.Rate > 0.0f)
				{
					state.Accumulator += emitter.Rate * dt;
					const int count = static_cast<int>(state.Accumulator);
					state.Accumulator -= static_cast<float>(count);
					Spawn(emitter, state, world, count);
				}
				if (emitter.EmitRequest > 0)
				{
					Spawn(emitter, state, world, emitter.EmitRequest);
					emitter.EmitRequest = 0;
				}
				if (emitter.Loop && emitter.Duration > 0.0f && state.Time > emitter.Duration)
				{
					state.Time = std::fmod(state.Time, emitter.Duration);
					if (emitter.Playing) Spawn(emitter, state, world, emitter.Burst);   // a burst each cycle
				}
			}
		}

		void Restart(Entity entity)
		{
			if (auto* state = entity.TryGetComponent<ParticleStateComponent>()) *state = {};
		}

		void RestartAll(Scene& scene)
		{
			for (auto [handle, state] : scene.View<ParticleStateComponent>().each()) state = {};
		}

		glm::vec4 ColorAt(const ParticleEmitterComponent& emitter, const Particle& particle)
		{
			const float t = std::clamp(particle.Age / particle.Lifetime, 0.0f, 1.0f);
			glm::vec4 color = glm::mix(emitter.ColorStart, emitter.ColorEnd, t);
			// Soft start: fade in over the first 10% (no popping).
			color.a *= std::min(1.0f, t * 10.0f);
			return color;
		}

		float SizeAt(const ParticleEmitterComponent& emitter, const Particle& particle)
		{
			const float t = std::clamp(particle.Age / particle.Lifetime, 0.0f, 1.0f);
			return std::max(0.0f, (emitter.SizeStart + (emitter.SizeEnd - emitter.SizeStart) * t) * particle.SizeScale);
		}

		size_t CountParticles(Scene& scene)
		{
			size_t count = 0;
			for (auto [handle, state] : scene.View<ParticleStateComponent>().each()) count += state.Particles.size();
			return count;
		}

		const std::vector<const char*>& PresetNames()
		{
			static const std::vector<const char*> names = { "Fire", "Smoke", "Sparks", "Fountain", "Snow", "Magic" };
			return names;
		}

		bool ApplyPreset(ParticleEmitterComponent& e, const char* name)
		{
			const ParticleEmitterComponent defaults;
			auto is = [&](const char* n) { return std::strcmp(name, n) == 0; };
			e = defaults;
			if (is("Fire"))
			{
				e.Rate = 60; e.LifetimeMin = 0.5f; e.LifetimeMax = 1.0f; e.SpeedMin = 0.6f; e.SpeedMax = 1.4f; e.ConeAngle = 15;
				e.SpawnRadius = 0.25f; e.SizeStart = 0.45f; e.SizeEnd = 0.1f; e.SizeRandom = 0.3f;
				e.ColorStart = { 1.0f, 0.75f, 0.3f, 1.0f }; e.ColorEnd = { 0.9f, 0.15f, 0.02f, 0.0f }; e.Intensity = 4.0f;
				e.Gravity = -0.3f; e.Additive = true; e.Spin = 1.0f;
			}
			else if (is("Smoke"))
			{
				e.Rate = 12; e.LifetimeMin = 3.0f; e.LifetimeMax = 4.5f; e.SpeedMin = 0.4f; e.SpeedMax = 0.8f; e.ConeAngle = 12;
				e.SpawnRadius = 0.2f; e.SizeStart = 0.4f; e.SizeEnd = 1.8f; e.SizeRandom = 0.3f;
				e.ColorStart = { 0.35f, 0.35f, 0.36f, 0.55f }; e.ColorEnd = { 0.6f, 0.6f, 0.62f, 0.0f }; e.Intensity = 1.0f;
				e.Gravity = -0.05f; e.Drag = 0.3f; e.Additive = false; e.Spin = 0.5f;
			}
			else if (is("Sparks"))
			{
				e.Rate = 40; e.LifetimeMin = 0.4f; e.LifetimeMax = 1.0f; e.SpeedMin = 3.0f; e.SpeedMax = 6.0f; e.ConeAngle = 35;
				e.SizeStart = 0.07f; e.SizeEnd = 0.02f; e.SizeRandom = 0.4f;
				e.ColorStart = { 1.0f, 0.85f, 0.45f, 1.0f }; e.ColorEnd = { 1.0f, 0.35f, 0.05f, 0.0f }; e.Intensity = 8.0f;
				e.Gravity = 1.0f; e.Additive = true;
			}
			else if (is("Fountain"))
			{
				e.Rate = 120; e.LifetimeMin = 1.2f; e.LifetimeMax = 1.8f; e.SpeedMin = 5.0f; e.SpeedMax = 6.0f; e.ConeAngle = 10;
				e.SizeStart = 0.1f; e.SizeEnd = 0.05f; e.SizeRandom = 0.3f; e.MaxParticles = 600;
				e.ColorStart = { 0.55f, 0.8f, 1.0f, 0.9f }; e.ColorEnd = { 0.8f, 0.9f, 1.0f, 0.0f }; e.Intensity = 1.5f;
				e.Gravity = 1.0f; e.Additive = false;
			}
			else if (is("Snow"))
			{
				e.Rate = 50; e.LifetimeMin = 6.0f; e.LifetimeMax = 8.0f; e.SpeedMin = 0.2f; e.SpeedMax = 0.5f; e.ConeAngle = 180;
				e.SpawnRadius = 8.0f; e.SizeStart = 0.08f; e.SizeEnd = 0.08f; e.SizeRandom = 0.4f; e.MaxParticles = 800;
				e.ColorStart = { 1.0f, 1.0f, 1.0f, 0.9f }; e.ColorEnd = { 1.0f, 1.0f, 1.0f, 0.0f }; e.Intensity = 1.2f;
				e.Gravity = 0.03f; e.Drag = 1.0f; e.Additive = false;
			}
			else if (is("Magic"))
			{
				e.Rate = 30; e.LifetimeMin = 1.5f; e.LifetimeMax = 2.5f; e.SpeedMin = 0.3f; e.SpeedMax = 0.8f; e.ConeAngle = 180;
				e.SpawnRadius = 0.5f; e.SizeStart = 0.15f; e.SizeEnd = 0.0f; e.SizeRandom = 0.5f;
				e.ColorStart = { 0.6f, 0.4f, 1.0f, 1.0f }; e.ColorEnd = { 0.3f, 0.9f, 1.0f, 0.0f }; e.Intensity = 5.0f;
				e.Gravity = -0.1f; e.Drag = 0.5f; e.Additive = true; e.Spin = 2.0f;
			}
			else
			{
				return false;
			}
			return true;
		}
	}
}
