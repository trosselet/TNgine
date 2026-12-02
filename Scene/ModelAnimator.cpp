#include "ModelAnimator.h"

#include <algorithm>
#include <cmath>
#include <map>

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

	namespace
	{
		float Advance(float time, float dt, float speed, float length, bool loop, bool& playing)
		{
			time += dt * speed;
			if (loop)
			{
				time = std::fmod(time, length);
				if (time < 0.0f) time += length;   // playing backwards
			}
			else if (time >= length || time <= 0.0f)
			{
				time = std::clamp(time, 0.0f, length);
				playing = false;   // stays on its last pose
			}
			return time;
		}

		void Apply(TransformComponent& transform, ModelAnimationChannel::Property target, const glm::vec4& value)
		{
			switch (target)
			{
			case ModelAnimationChannel::Property::Translation: transform.Position = glm::vec3(value); break;
			case ModelAnimationChannel::Property::Scale: transform.Scale = glm::vec3(value); break;
			case ModelAnimationChannel::Property::Rotation:
				transform.Rotation = glm::eulerAngles(glm::normalize(glm::quat(value.w, value.x, value.y, value.z)));
				break;
			}
		}

		glm::vec4 Blend(ModelAnimationChannel::Property target, const glm::vec4& a, const glm::vec4& b, float weight)
		{
			if (target == ModelAnimationChannel::Property::Rotation)
			{
				const glm::quat q = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), weight);
				return glm::vec4(q.x, q.y, q.z, q.w);
			}
			return a + (b - a) * weight;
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
			animator.Time = Advance(animator.Time, dt, animator.Speed, std::max(clip->Duration, 1e-4f), animator.Loop, animator.Playing);

			// Fading from another clip: both play, the new one's share grows to 1.
			const ModelAnimation* from = animator.FadeFrom.empty() ? nullptr : FindClip(animator, animator.FadeFrom);
			if (from && animator.FadeDuration > 0.0f)
			{
				bool fromPlaying = true;
				animator.FadeFromTime = Advance(animator.FadeFromTime, dt, animator.Speed, std::max(from->Duration, 1e-4f), animator.Loop, fromPlaying);
				animator.Fade = std::min(animator.Fade + dt / animator.FadeDuration, 1.0f);
				if (animator.Fade < 1.0f)
				{
					SampleBlend(scene, animator, *from, animator.FadeFromTime, *clip, animator.Time, animator.Fade);
					continue;
				}
			}
			animator.FadeFrom.clear();
			Sample(scene, animator, *clip, animator.Time);
		}
	}

	const ModelAnimation* FindClip(const AnimatorComponent& animator, const std::string& name)
	{
		if (!animator.Clips) return nullptr;
		for (const ModelAnimation& clip : *animator.Clips)
		{
			if (clip.Name == name) return &clip;
		}
		return nullptr;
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
			Apply(node.GetTransform(), channel.Target, ValueAt(channel, time));
		}
	}

	void SampleBlend(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& from, float fromTime,
		const ModelAnimation& to, float toTime, float weight)
	{
		// Each animated property of each node: its value in either clip (one clip alone: that one).
		struct Pair { glm::vec4 From, To; bool HasFrom = false, HasTo = false; };
		std::map<std::pair<int, int>, Pair> values;
		for (const ModelAnimationChannel& channel : from.Channels)
		{
			if (channel.Values.empty()) continue;
			Pair& pair = values[{ channel.Node, static_cast<int>(channel.Target) }];
			pair.From = ValueAt(channel, fromTime);
			pair.HasFrom = true;
		}
		for (const ModelAnimationChannel& channel : to.Channels)
		{
			if (channel.Values.empty()) continue;
			Pair& pair = values[{ channel.Node, static_cast<int>(channel.Target) }];
			pair.To = ValueAt(channel, toTime);
			pair.HasTo = true;
		}
		for (const auto& [key, pair] : values)
		{
			const int nodeIndex = key.first;
			if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= animator.Nodes.size()) continue;
			Entity node = scene.FindEntityByUUID(animator.Nodes[static_cast<size_t>(nodeIndex)]);
			if (!node) continue;
			const auto target = static_cast<ModelAnimationChannel::Property>(key.second);
			const glm::vec4 a = pair.HasFrom ? pair.From : pair.To;
			const glm::vec4 b = pair.HasTo ? pair.To : pair.From;
			Apply(node.GetTransform(), target, Blend(target, a, b, weight));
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
