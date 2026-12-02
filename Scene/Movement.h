#ifndef MOVEMENT_H__INCLUDED
#define MOVEMENT_H__INCLUDED

#include "Scene.h"

namespace TNgine
{
	// Ready-made movements, like Unreal's movement components (no script needed):
	//   RotatingMovementComponent    spins at a rate per axis
	//   ProjectileMovementComponent  flies from its forward axis, falls, bounces or sticks, expires
	//   SpringArmComponent           holds its children (a camera) behind it at a length, pulled in by walls
	//   TrailComponent               leaves a fading ribbon behind it (drawn by SceneRenderer)
	namespace Movement
	{
		// The game starts: projectiles take their initial speed, trails start empty.
		void Begin(Scene& scene);
		// Spins, flies, trails: after the scripts each frame.
		void Update(Scene& scene, float dt);
		// Spring arms: last, once everything else has moved this frame.
		void UpdateSpringArms(Scene& scene, float dt);
	}
}

#endif // !MOVEMENT_H__INCLUDED
