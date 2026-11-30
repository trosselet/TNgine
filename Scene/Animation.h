#ifndef ANIMATION_H__INCLUDED
#define ANIMATION_H__INCLUDED

// Keyframe animation of an entity's transform (AnimationComponent, saved with the scene): position,
// rotation and scale at given times, blended in between (rotations along the shortest arc),
// played once, looping or back and forth. Doors, lifts, platforms, spinning signs, intro moves.

#include "Scene.h"

namespace TNgine
{
	namespace Animation
	{
		// Advances every playing animation and writes the sampled transform.
		void Update(Scene& scene, float dt);
		// The transform at a time (local to the parent). False without keys.
		bool Sample(const AnimationComponent& animation, float time, TransformComponent& out);
		// Where `time` falls in the clip with the play mode (loop wraps, ping-pong bounces, once clamps).
		float ClipTime(const AnimationComponent& animation, float time);
		float Length(const AnimationComponent& animation);
		// Adds (or replaces, at the same time) a key with the entity's current transform; keeps keys sorted.
		void AddKey(AnimationComponent& animation, float time, const TransformComponent& transform);
		// Starts every animation marked PlayOnStart from its beginning (game start).
		void StartAll(Scene& scene);
	}
}

#endif // !ANIMATION_H__INCLUDED
