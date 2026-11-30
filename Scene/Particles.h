#ifndef PARTICLES_H__INCLUDED
#define PARTICLES_H__INCLUDED

// Particle systems (fire, smoke, sparks, fountains, snow): ParticleEmitterComponent holds the
// settings (saved with the scene); the live particles are in ParticleStateComponent (not saved).
// Particles::Update simulates every emitter; SceneRenderer draws them as camera-facing soft discs,
// alpha blended (sorted back to front) or additive (glowing, through the bloom).

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "Scene.h"

namespace TNgine
{
	struct Particle
	{
		glm::vec3 Position = glm::vec3(0.0f);   // world space, or the emitter's space (WorldSpace off)
		glm::vec3 Velocity = glm::vec3(0.0f);
		float Age = 0.0f;
		float Lifetime = 1.0f;
		float SizeScale = 1.0f;                 // per-particle variation
		float Rotation = 0.0f;
		float Spin = 0.0f;
	};

	struct ParticleStateComponent
	{
		std::vector<Particle> Particles;
		float Time = 0.0f;           // since the emitter started
		float Accumulator = 0.0f;    // fractional particles still to emit
		bool Started = false;
		uint32_t Random = 0x9E3779B9u;
	};

	namespace Particles
	{
		// Emits, moves and ages the particles of every active emitter (inactive ones are cleared).
		void Update(Scene& scene, float dt);
		// Back to the start: no particles, the burst again.
		void Restart(Entity entity);
		void RestartAll(Scene& scene);

		// Colour (sRGB + alpha) and size of a particle at its age, from its emitter.
		glm::vec4 ColorAt(const ParticleEmitterComponent& emitter, const Particle& particle);
		float SizeAt(const ParticleEmitterComponent& emitter, const Particle& particle);
		size_t CountParticles(Scene& scene);

		// Ready-made settings: "Fire", "Smoke", "Sparks", "Fountain", "Snow", "Magic".
		bool ApplyPreset(ParticleEmitterComponent& emitter, const char* name);
		const std::vector<const char*>& PresetNames();
	}
}

#endif // !PARTICLES_H__INCLUDED
