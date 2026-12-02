#include "ModelAnimator.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Components.h"

namespace TNgine::ModelAnimator
{
	namespace
	{
		// The channel's value at `time`: between the two keys around it (held before the first and after the last).
		glm::vec4 ValueAt(const ModelAnimationChannel& channel, float time)
		{
			const std::vector<float>& times = channel.Times;
			if (times.size() == 1 || time <= times.front()) return channel.Values.front();
			if (time >= times.back()) return channel.Values.back();
			const size_t next = static_cast<size_t>(std::upper_bound(times.begin(), times.end(), time) - times.begin());
			const size_t previous = next - 1;
			if (channel.Mode == ModelAnimationChannel::Interpolation::Step) return channel.Values[previous];
			const float span = times[next] - times[previous];
			const float t = span > 1e-8f ? (time - times[previous]) / span : 0.0f;
			const glm::vec4& a = channel.Values[previous];
			const glm::vec4& b = channel.Values[next];
			if (channel.Target == ModelAnimationChannel::Property::Rotation)
			{
				const glm::quat q = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), t);
				return glm::vec4(q.x, q.y, q.z, q.w);
			}
			return a + (b - a) * t;
		}
	}

	void Begin(Scene& scene)
	{
		for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
		{
			animator.Time = 0.0f;
			animator.Playing = animator.PlayOnStart && FindClip(animator) != nullptr;
		}
	}

	void Update(Scene& scene, float dt)
	{
		for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
		{
			if (!animator.Playing || !scene.IsActive(scene.Wrap(handle))) continue;
			const ModelAnimation* clip = FindClip(animator);
			if (!clip) { animator.Playing = false; continue; }
			animator.Time += dt * animator.Speed;
			const float length = std::max(clip->Duration, 1e-4f);
			if (animator.Loop)
			{
				animator.Time = std::fmod(animator.Time, length);
				if (animator.Time < 0.0f) animator.Time += length;   // playing backwards
			}
			else if (animator.Time >= length || animator.Time <= 0.0f)
			{
				animator.Time = std::clamp(animator.Time, 0.0f, length);
				animator.Playing = false;   // stays on its last pose
			}
			Sample(scene, animator, *clip, animator.Time);
		}
	}

	const ModelAnimation* FindClip(const AnimatorComponent& animator)
	{
		if (!animator.Clips || animator.Clips->empty()) return nullptr;
		for (const ModelAnimation& clip : *animator.Clips)
		{
			if (clip.Name == animator.Clip) return &clip;
		}
		return animator.Clip.empty() ? &animator.Clips->front() : nullptr;
	}

	void Sample(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& clip, float time)
	{
		for (const ModelAnimationChannel& channel : clip.Channels)
		{
			if (channel.Node < 0 || static_cast<size_t>(channel.Node) >= animator.Nodes.size() || channel.Values.empty()) continue;
			Entity node = scene.FindEntityByUUID(animator.Nodes[static_cast<size_t>(channel.Node)]);
			if (!node) continue;
			TransformComponent& transform = node.GetTransform();
			const glm::vec4 value = ValueAt(channel, time);
			switch (channel.Target)
			{
			case ModelAnimationChannel::Property::Translation: transform.Position = glm::vec3(value); break;
			case ModelAnimationChannel::Property::Scale: transform.Scale = glm::vec3(value); break;
			case ModelAnimationChannel::Property::Rotation:
				transform.Rotation = glm::eulerAngles(glm::normalize(glm::quat(value.w, value.x, value.y, value.z)));
				break;
			}
		}
	}

	void JointMatrices(Scene& scene, Entity mesh, std::vector<glm::mat4>& out)
	{
		out.clear();
		const auto* skin = mesh.TryGetComponent<SkinnedMeshComponent>();
		if (!skin || skin->Joints.empty()) return;
		const glm::mat4 toMesh = glm::inverse(scene.GetWorldMatrix(mesh));
		out.reserve(skin->Joints.size());
		for (size_t j = 0; j < skin->Joints.size(); ++j)
		{
			Entity joint = scene.FindEntityByUUID(skin->Joints[j]);
			const glm::mat4 world = joint ? scene.GetWorldMatrix(joint) : scene.GetWorldMatrix(mesh);
			out.push_back(toMesh * world * (j < skin->InverseBind.size() ? skin->InverseBind[j] : glm::mat4(1.0f)));
		}
	}
}
