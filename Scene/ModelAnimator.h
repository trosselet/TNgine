#ifndef MODEL_ANIMATOR_H__INCLUDED
#define MODEL_ANIMATOR_H__INCLUDED

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Scene.h"
#include "Components.h"

namespace TNgine
{
	struct ModelAnimation;

	// Plays imported model clips (AnimatorComponent) on the model's node entities: one motion (a clip
	// or a blend tree) with cross-fades, then layers over it. Gives the renderer the joint matrices of
	// skinned meshes (SkinnedMeshComponent).
	namespace ModelAnimator
	{
		// The game starts: animators with PlayOnStart play their motion from the start.
		void Begin(Scene& scene);
		// Advances the playing animators and poses their nodes.
		void Update(Scene& scene, float dt);

		// Feet on the ground, hands and heads to their targets (AnimatorComponent::IK), over the pose of
		// Update. Once everything has moved for the frame.
		void ApplyIK(Scene& scene, float dt);

		// The clip an animator plays (its Clip by name, else the first); null when it has none.
		const ModelAnimation* FindClip(const AnimatorComponent& animator);
		const ModelAnimation* FindClip(const AnimatorComponent& animator, const std::string& name);   // by name only
		// What a name plays: a blend tree of the animator, else a clip of the model.
		bool HasMotion(const AnimatorComponent& animator, const std::string& name);
		// How long one round of a motion takes, in seconds (a blend tree: at its parameters' values now).
		float MotionLength(const AnimatorComponent& animator, const std::string& name);

		// Each clip's share in a blend tree at a point of its parameters (they add up to 1).
		std::vector<float> BlendWeights(const AnimatorBlendTree& tree, float x, float y);

		// Sets the node entities to the clip's pose at `time` (seconds).
		void Sample(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& clip, float time);
		// The same, blended: `from` at `fromTime` weighted 1 - weight, `to` at `toTime` weighted `weight`.
		// A property only one clip animates keeps that clip's value.
		void SampleBlend(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& from, float fromTime,
			const ModelAnimation& to, float toTime, float weight);

		// Skinning matrices of a skinned mesh entity: mesh space -> posed mesh space, one per joint
		// (inverse of the mesh's world x the joint's world x its inverse bind matrix). Empty when not skinned.
		void JointMatrices(Scene& scene, Entity mesh, std::vector<glm::mat4>& out);
	}
}

#endif // !MODEL_ANIMATOR_H__INCLUDED
