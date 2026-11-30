#include "Animation.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

namespace TNgine::Animation
{
	float Length(const AnimationComponent& animation)
	{
		return animation.Keys.empty() ? 0.0f : animation.Keys.back().Time;
	}

	float ClipTime(const AnimationComponent& animation, float time)
	{
		const float length = Length(animation);
		if (length <= 0.0f) return 0.0f;
		switch (animation.Mode)
		{
		case AnimationComponent::PlayMode::Loop:
			return std::fmod(std::max(time, 0.0f), length);
		case AnimationComponent::PlayMode::PingPong:
		{
			const float t = std::fmod(std::max(time, 0.0f), length * 2.0f);
			return t <= length ? t : length * 2.0f - t;
		}
		default:
			return std::clamp(time, 0.0f, length);
		}
	}

	bool Sample(const AnimationComponent& animation, float time, TransformComponent& out)
	{
		const auto& keys = animation.Keys;
		if (keys.empty()) return false;
		if (keys.size() == 1 || time <= keys.front().Time)
		{
			out.Position = keys.front().Position;
			out.Rotation = keys.front().Rotation;
			out.Scale = keys.front().Scale;
			return true;
		}
		if (time >= keys.back().Time)
		{
			out.Position = keys.back().Position;
			out.Rotation = keys.back().Rotation;
			out.Scale = keys.back().Scale;
			return true;
		}
		auto next = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const AnimationComponent::Key& k) { return t < k.Time; });
		const AnimationComponent::Key& b = *next;
		const AnimationComponent::Key& a = *(next - 1);
		const float span = b.Time - a.Time;
		float t = span > 1e-6f ? (time - a.Time) / span : 1.0f;
		if (animation.Smooth) t = t * t * (3.0f - 2.0f * t);   // ease in and out
		out.Position = glm::mix(a.Position, b.Position, t);
		out.Scale = glm::mix(a.Scale, b.Scale, t);
		out.Rotation = glm::eulerAngles(glm::slerp(glm::quat(a.Rotation), glm::quat(b.Rotation), t));
		return true;
	}

	void AddKey(AnimationComponent& animation, float time, const TransformComponent& transform)
	{
		time = std::max(time, 0.0f);
		AnimationComponent::Key key;
		key.Time = time;
		key.Position = transform.Position;
		key.Rotation = transform.Rotation;
		key.Scale = transform.Scale;
		auto& keys = animation.Keys;
		for (auto& existing : keys)
		{
			if (std::abs(existing.Time - time) < 1e-4f)
			{
				existing = key;
				return;
			}
		}
		keys.push_back(key);
		std::sort(keys.begin(), keys.end(), [](const auto& x, const auto& y) { return x.Time < y.Time; });
	}

	void StartAll(Scene& scene)
	{
		for (auto [handle, animation] : scene.View<AnimationComponent>().each())
		{
			animation.Time = 0.0f;
			animation.Playing = animation.PlayOnStart;
		}
	}

	void Update(Scene& scene, float dt)
	{
		for (auto [handle, animation] : scene.View<AnimationComponent>().each())
		{
			if (!animation.Playing || animation.Keys.empty() || !scene.IsActive(scene.Wrap(handle))) continue;
			animation.Time += dt * animation.Speed;
			if (animation.Mode == AnimationComponent::PlayMode::Once && animation.Time >= Length(animation)) animation.Playing = false;   // ends on its last key
			TransformComponent sampled;
			if (Sample(animation, ClipTime(animation, animation.Time), sampled))
			{
				TransformComponent& transform = scene.Wrap(handle).GetTransform();
				transform.Position = sampled.Position;
				transform.Rotation = sampled.Rotation;
				transform.Scale = sampled.Scale;
			}
		}
	}
}
