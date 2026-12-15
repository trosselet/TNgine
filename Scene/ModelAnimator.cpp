#include "ModelAnimator.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Components.h"

namespace TNgine::ModelAnimator
{
	namespace
	{
		using Property = ModelAnimationChannel::Property;

		using NodePose = AnimatorNodePose;
		using Pose = std::vector<NodePose>;

		float Share(float& total, float weight)
		{
			total += weight;
			return weight / total;
		}

		// The two keys around a time, and how far between them (held before the first and after the last).
		void KeysAt(const ModelAnimationChannel& channel, float time, size_t& previous, size_t& next, float& t)
		{
			const std::vector<float>& times = channel.Times;
			t = 0.0f;
			if (times.size() == 1 || time <= times.front()) { previous = next = 0; return; }
			if (time >= times.back()) { previous = next = times.size() - 1; return; }
			next = static_cast<size_t>(std::upper_bound(times.begin(), times.end(), time) - times.begin());
			previous = next - 1;
			if (channel.Mode == ModelAnimationChannel::Interpolation::Step) { next = previous; return; }
			const float span = times[next] - times[previous];
			t = span > 1e-8f ? (time - times[previous]) / span : 0.0f;
		}

		glm::quat ToQuat(const glm::vec4& v) { return glm::quat(v.w, v.x, v.y, v.z); }

		void AddClip(Pose& pose, const ModelAnimation& clip, float time, float weight)
		{
			if (weight <= 0.0f) return;
			for (const ModelAnimationChannel& channel : clip.Channels)
			{
				if (channel.Node < 0 || static_cast<size_t>(channel.Node) >= pose.size() || channel.Times.empty()) continue;
				NodePose& node = pose[static_cast<size_t>(channel.Node)];
				size_t a, b;
				float t;
				KeysAt(channel, time, a, b, t);
				if (channel.Target == Property::Weights)
				{
					const size_t count = channel.Weights.size() / channel.Times.size();
					if (count == 0) continue;
					if (node.Morph.size() < count) node.Morph.resize(count, 0.0f);
					const float share = Share(node.MorphWeight, weight);
					for (size_t i = 0; i < count; ++i)
					{
						const float value = channel.Weights[a * count + i] * (1.0f - t) + channel.Weights[b * count + i] * t;
						node.Morph[i] += (value - node.Morph[i]) * share;
					}
					continue;
				}
				if (channel.Values.size() < channel.Times.size()) continue;
				const glm::vec4 &va = channel.Values[a], &vb = channel.Values[b];
				switch (channel.Target)
				{
				case Property::Translation: node.Position = glm::mix(node.Position, glm::vec3(va + (vb - va) * t), Share(node.PositionWeight, weight)); break;
				case Property::Scale: node.Scale = glm::mix(node.Scale, glm::vec3(va + (vb - va) * t), Share(node.ScaleWeight, weight)); break;
				case Property::Rotation: node.Rotation = glm::slerp(node.Rotation, glm::slerp(ToQuat(va), ToQuat(vb), t), Share(node.RotationWeight, weight)); break;
				default: break;
				}
			}
		}

		// `to` over `from`, by its share; a property only one has keeps that one's value.
		void Mix(Pose& from, const Pose& to, float weight)
		{
			for (size_t i = 0; i < from.size() && i < to.size(); ++i)
			{
				NodePose& a = from[i];
				const NodePose& b = to[i];
				if (b.PositionWeight > 0.0f) a.Position = a.PositionWeight > 0.0f ? glm::mix(a.Position, b.Position, weight) : b.Position;
				if (b.RotationWeight > 0.0f) a.Rotation = a.RotationWeight > 0.0f ? glm::slerp(a.Rotation, b.Rotation, weight) : b.Rotation;
				if (b.ScaleWeight > 0.0f) a.Scale = a.ScaleWeight > 0.0f ? glm::mix(a.Scale, b.Scale, weight) : b.Scale;
				if (b.MorphWeight > 0.0f)
				{
					if (a.MorphWeight <= 0.0f) a.Morph = b.Morph;
					else for (size_t m = 0; m < a.Morph.size() && m < b.Morph.size(); ++m) a.Morph[m] += (b.Morph[m] - a.Morph[m]) * weight;
				}
				a.PositionWeight += b.PositionWeight;
				a.RotationWeight += b.RotationWeight;
				a.ScaleWeight += b.ScaleWeight;
				a.MorphWeight += b.MorphWeight;
			}
		}

		Entity NodeEntity(Scene& scene, const AnimatorComponent& animator, size_t node)
		{
			return scene.FindEntityByUUID(animator.Nodes[node]);
		}

		void Apply(Scene& scene, const AnimatorComponent& animator, const Pose& pose)
		{
			for (size_t i = 0; i < pose.size() && i < animator.Nodes.size(); ++i)
			{
				const NodePose& p = pose[i];
				if (p.PositionWeight + p.RotationWeight + p.ScaleWeight + p.MorphWeight <= 0.0f) continue;
				Entity node = NodeEntity(scene, animator, i);
				if (!node) continue;
				TransformComponent& transform = node.GetTransform();
				if (p.PositionWeight > 0.0f) transform.Position = p.Position;
				if (p.RotationWeight > 0.0f) transform.Rotation = glm::eulerAngles(glm::normalize(p.Rotation));
				if (p.ScaleWeight > 0.0f) transform.Scale = p.Scale;
				if (p.MorphWeight > 0.0f)
				{
					// On the mesh, or on its parts when it has several materials.
					auto set = [&](Entity entity)
					{
						auto* morph = entity.TryGetComponent<MorphTargetsComponent>();
						if (!morph) return;
						for (size_t m = 0; m < p.Morph.size() && m < morph->Weights.size(); ++m) morph->Weights[m] = p.Morph[m];
					};
					set(node);
					for (entt::entity child : node.GetChildren()) set(scene.Wrap(child));
				}
			}
		}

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

		const AnimatorBlendTree* FindTree(const AnimatorComponent& animator, const std::string& name)
		{
			for (const AnimatorBlendTree& tree : animator.BlendTrees) if (!name.empty() && tree.Name == name) return &tree;
			return nullptr;
		}

		std::vector<float> WeightsNow(const AnimatorComponent& animator, const AnimatorBlendTree& tree)
		{
			return BlendWeights(tree, animator.GetFloat(tree.ParameterX), animator.GetFloat(tree.ParameterY));
		}

		// A motion's pose at `time` of its `length`: its clips are all at the same point of their cycle
		// (a walk and a run of different lengths keep their feet together).
		void AddMotion(const AnimatorComponent& animator, const std::string& name, const ModelAnimation* fallback, float time, float length, Pose& pose)
		{
			if (const AnimatorBlendTree* tree = FindTree(animator, name))
			{
				const std::vector<float> weights = WeightsNow(animator, *tree);
				for (size_t i = 0; i < weights.size(); ++i)
				{
					if (weights[i] <= 0.001f) continue;
					if (const ModelAnimation* clip = FindClip(animator, tree->Clips[i].Clip)) AddClip(pose, *clip, time / std::max(length, 1e-4f) * clip->Duration, weights[i]);
				}
				return;
			}
			const ModelAnimation* clip = FindClip(animator, name);
			if (!clip) clip = fallback;
			if (clip) AddClip(pose, *clip, time, 1.0f);
		}

		// The length of a motion now. A blend tree's changes with its parameters: the time follows, so
		// that the cycle goes on from where it was.
		float Follow(const AnimatorComponent& animator, const std::string& name, const ModelAnimation* fallback, float& time, float& last)
		{
			float length = MotionLength(animator, name);
			if (length <= 0.0f && fallback) length = fallback->Duration;
			length = std::max(length, 1e-4f);
			if (last > 0.0f && last != length && FindTree(animator, name)) time *= length / last;
			last = length;
			return length;
		}

		// Which nodes a layer moves: all of them, or a bone and what hangs from it.
		const std::vector<uint8>& MaskOf(Scene& scene, const AnimatorComponent& animator, AnimatorLayer& layer)
		{
			if (layer.NodeMask.size() == animator.Nodes.size() && layer.NodeMaskFor == layer.Mask) return layer.NodeMask;
			layer.NodeMaskFor = layer.Mask;
			layer.NodeMask.assign(animator.Nodes.size(), layer.Mask.empty() ? 1 : 0);
			if (layer.Mask.empty()) return layer.NodeMask;
			for (size_t i = 0; i < animator.Nodes.size(); ++i)
			{
				for (Entity e = NodeEntity(scene, animator, i); e; e = e.GetParent())
				{
					if (e.GetName() != layer.Mask) continue;
					layer.NodeMask[i] = 1;
					break;
				}
			}
			return layer.NodeMask;
		}

		// A layer over the pose: in its place (by weight), or added to it (what its motion changes since
		// its first frame). Where nothing is animated yet, over the model's rest pose.
		void AddLayer(Scene& scene, const AnimatorComponent& animator, AnimatorLayer& layer, const Pose& motion, const Pose* first, float weight, Pose& pose)
		{
			const std::vector<uint8>& mask = MaskOf(scene, animator, layer);
			for (size_t i = 0; i < pose.size(); ++i)
			{
				if (!mask[i]) continue;
				NodePose& p = pose[i];
				const NodePose& m = motion[i];
				const AnimatorComponent::RestNode& rest = animator.Rest[i];
				if (m.PositionWeight > 0.0f)
				{
					if (p.PositionWeight <= 0.0f) p.Position = rest.Position;
					p.Position = first ? p.Position + (m.Position - (*first)[i].Position) * weight : glm::mix(p.Position, m.Position, weight);
					p.PositionWeight = 1.0f;
				}
				if (m.RotationWeight > 0.0f)
				{
					if (p.RotationWeight <= 0.0f) p.Rotation = rest.Rotation;
					p.Rotation = first ? p.Rotation * glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::inverse((*first)[i].Rotation) * m.Rotation, weight) : glm::slerp(p.Rotation, m.Rotation, weight);
					p.RotationWeight = 1.0f;
				}
				if (m.ScaleWeight > 0.0f)
				{
					if (p.ScaleWeight <= 0.0f) p.Scale = rest.Scale;
					p.Scale = first ? p.Scale * glm::mix(glm::vec3(1.0f), m.Scale / glm::max((*first)[i].Scale, glm::vec3(1e-4f)), weight) : glm::mix(p.Scale, m.Scale, weight);
					p.ScaleWeight = 1.0f;
				}
				if (m.MorphWeight > 0.0f)
				{
					if (p.MorphWeight <= 0.0f) p.Morph = rest.Morph;
					p.Morph.resize(m.Morph.size(), 0.0f);
					for (size_t k = 0; k < m.Morph.size(); ++k)
					{
						p.Morph[k] += first ? (m.Morph[k] - (*first)[i].Morph[k]) * weight : (m.Morph[k] - p.Morph[k]) * weight;
					}
					p.MorphWeight = 1.0f;
				}
			}
		}

		const AnimatorState* FindState(const AnimatorComponent& animator, const std::string& name)
		{
			for (const AnimatorState& state : animator.States) if (state.Name == name) return &state;
			return nullptr;
		}

		void Enter(AnimatorComponent& animator, const AnimatorState& state, float fade)
		{
			if (!animator.State.empty() && fade > 0.0f) animator.BeginFade(fade);
			else animator.EndFade();
			animator.State = state.Name;
			animator.Clip = state.Motion;
			animator.StateSpeed = state.Speed;
			animator.StateLoop = state.Loop;
			animator.Length = 0.0f;
			animator.Time = animator.Speed * state.Speed < 0.0f ? MotionLength(animator, state.Motion) : 0.0f;   // backwards: from its end
			animator.Progress = animator.PreviousProgress = 0.0f;
			animator.Playing = true;
		}

		bool Holds(const AnimatorComponent& animator, const AnimatorCondition& condition)
		{
			const float value = animator.GetFloat(condition.Parameter);
			switch (condition.Is)
			{
			case AnimatorCondition::Test::Greater: return value > condition.Value;
			case AnimatorCondition::Test::Less:    return value < condition.Value;
			case AnimatorCondition::Test::Off:     return value == 0.0f;
			default:                               return value != 0.0f;
			}
		}

		// Whether the last frame reached the part of the motion a transition waits for (each time
		// around when it loops).
		bool AtExit(const AnimatorComponent& animator, float exit)
		{
			if (exit < 0.0f) return true;
			if (animator.Progress < exit - 1e-4f) return false;
			if (!animator.StateLoop || exit >= 1.0f) return true;
			return animator.PreviousProgress < exit || std::floor(animator.Progress - exit) != std::floor(animator.PreviousProgress - exit);
		}

		// The state machine: where it should be this frame.
		void FollowTransitions(AnimatorComponent& animator)
		{
			if (!animator.WantedState.empty())
			{
				if (const AnimatorState* state = FindState(animator, animator.WantedState)) Enter(animator, *state, animator.WantedFade);
				animator.WantedState.clear();
			}
			if (animator.State.empty())
			{
				if (!animator.Playing) return;
				const AnimatorState* entry = FindState(animator, animator.EntryState);
				Enter(animator, entry ? *entry : animator.States.front(), 0.0f);
			}
			for (const bool any : { true, false })
			{
				for (const AnimatorTransition& transition : animator.Transitions)
				{
					if (transition.From.empty() != any || (!any && transition.From != animator.State) || (any && transition.To == animator.State)) continue;
					if (transition.Conditions.empty() && transition.ExitTime < 0.0f) continue;   // nothing to wait for: not set up yet
					const AnimatorState* to = FindState(animator, transition.To);
					if (!to || !AtExit(animator, transition.ExitTime)) continue;
					if (!std::all_of(transition.Conditions.begin(), transition.Conditions.end(), [&](const AnimatorCondition& c) { return Holds(animator, c); })) continue;
					for (const AnimatorCondition& condition : transition.Conditions)
					{
						if (condition.Is == AnimatorCondition::Test::Trigger) animator.ResetTrigger(condition.Parameter);
					}
					Enter(animator, *to, transition.Duration);
					return;
				}
			}
		}

		void RememberRest(Scene& scene, AnimatorComponent& animator)
		{
			if (animator.Rest.size() == animator.Nodes.size()) return;
			animator.Rest.assign(animator.Nodes.size(), {});
			for (size_t i = 0; i < animator.Nodes.size(); ++i)
			{
				Entity node = NodeEntity(scene, animator, i);
				if (!node) continue;
				const TransformComponent& transform = node.GetTransform();
				animator.Rest[i].Position = transform.Position;
				animator.Rest[i].Rotation = transform.GetRotationQuat();
				animator.Rest[i].Scale = transform.Scale;
				if (const auto* morph = node.TryGetComponent<MorphTargetsComponent>()) animator.Rest[i].Morph = morph->Weights;
				else for (entt::entity child : node.GetChildren())
				{
					if (const auto* part = scene.Wrap(child).TryGetComponent<MorphTargetsComponent>()) { animator.Rest[i].Morph = part->Weights; break; }
				}
			}
		}
	}

	void Begin(Scene& scene)
	{
		for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
		{
			animator.Rest.clear();
			RememberRest(scene, animator);
			animator.Time = 0.0f;
			animator.Length = 0.0f;
			animator.State.clear();
			animator.WantedState.clear();
			animator.StateSpeed = 1.0f;
			animator.Manual = false;
			animator.EndFade();
			animator.Playing = animator.PlayOnStart && (!animator.States.empty() || FindClip(animator) != nullptr || HasMotion(animator, animator.Clip));
			for (AnimatorLayer& layer : animator.Layers)
			{
				layer.Time = layer.Length = 0.0f;
				layer.Playing = layer.PlayOnStart && HasMotion(animator, layer.Motion);
				layer.Level = layer.Playing ? 1.0f : 0.0f;
				layer.Applied = false;
			}
		}
	}

	void Update(Scene& scene, float dt)
	{
		for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
		{
			bool layers = false;
			for (const AnimatorLayer& layer : animator.Layers) layers = layers || layer.Playing || layer.Level > 0.0f || layer.Applied;
			// (a state whose motion ended still waits for its transitions)
			const bool machine = !animator.States.empty() && !animator.Manual && (animator.Playing || !animator.State.empty());
			if ((!animator.Playing && !layers && !machine) || !scene.IsActive(scene.Wrap(handle))) continue;
			RememberRest(scene, animator);
			if (machine) FollowTransitions(animator);

			// ---- The motion under everything ----
			Pose pose(animator.Nodes.size());
			const ModelAnimation* clip = machine ? FindClip(animator, animator.Clip) : FindClip(animator);   // (an empty name: the first one; a state's: none)
			const float speed = animator.Speed * animator.StateSpeed;
			animator.PreviousProgress = animator.Progress;
			const bool hasMotion = clip || HasMotion(animator, animator.Clip);
			if (machine && !hasMotion) animator.Progress += dt;   // a state without a motion: its exit time is in seconds
			if (animator.Playing && !hasMotion) animator.Playing = false;
			if (hasMotion && (animator.Playing || animator.Time > 0.0f))   // stopped: its last pose stays under the layers
			{
				const float length = Follow(animator, animator.Clip, clip, animator.Time, animator.Length);
				if (animator.Playing)
				{
					animator.Time = Advance(animator.Time, dt, speed, length, animator.Loops(), animator.Playing);
					animator.Progress += std::abs(dt * speed) / length;
					if (!animator.Playing) animator.Progress = std::max(animator.Progress, 1.0f);
				}

				// Fading from another: both play, the new one's share grows to 1.
				const bool frozen = !animator.FadePose.empty();   // from a still pose: that fade was cut short
				bool fading = (frozen || (!animator.FadeFrom.empty() && HasMotion(animator, animator.FadeFrom))) && animator.FadeDuration > 0.0f;
				if (fading)
				{
					bool fromPlaying = true;
					float fromLength = 1.0f;
					if (!frozen)
					{
						fromLength = Follow(animator, animator.FadeFrom, nullptr, animator.FadeFromTime, animator.FadeFromLength);
						animator.FadeFromTime = Advance(animator.FadeFromTime, dt, animator.Speed * animator.FadeFromSpeed, fromLength, animator.FadeFromLoop, fromPlaying);
					}
					animator.Fade = std::min(animator.Fade + dt / animator.FadeDuration, 1.0f);
					fading = animator.Fade < 1.0f;
					if (fading)
					{
						if (frozen) pose = animator.FadePose;
						else AddMotion(animator, animator.FadeFrom, nullptr, animator.FadeFromTime, fromLength, pose);
						Pose to(animator.Nodes.size());
						AddMotion(animator, animator.Clip, clip, animator.Time, length, to);
						Mix(pose, to, animator.Fade);
						animator.BasePose = pose;
					}
				}
				if (!fading)
				{
					animator.EndFade();
					AddMotion(animator, animator.Clip, clip, animator.Time, length, pose);
				}
			}

			// ---- The layers, in order ----
			for (AnimatorLayer& layer : animator.Layers)
			{
				if (!layer.Playing && layer.Level <= 0.0f && !layer.Applied) continue;
				if (!HasMotion(animator, layer.Motion)) { layer.Playing = layer.Applied = false; layer.Level = 0.0f; continue; }
				const float length = Follow(animator, layer.Motion, nullptr, layer.Time, layer.Length);
				if (layer.Playing) layer.Time = Advance(layer.Time, dt, layer.Speed, length, layer.Loop, layer.Playing);
				const float step = layer.Fade > 0.0f ? dt / layer.Fade : 1.0f;
				layer.Level = std::clamp(layer.Level + (layer.Playing ? step : -step), 0.0f, 1.0f);
				const float weight = std::clamp(layer.Weight, 0.0f, 1.0f) * layer.Level;

				Pose motion(animator.Nodes.size());
				AddMotion(animator, layer.Motion, nullptr, layer.Time, length, motion);
				Pose first;
				if (layer.Additive)
				{
					first.resize(animator.Nodes.size());
					AddMotion(animator, layer.Motion, nullptr, 0.0f, length, first);
				}
				AddLayer(scene, animator, layer, motion, layer.Additive ? &first : nullptr, weight, pose);
				layer.Applied = weight > 0.0f;   // (once more at 0 when it ends: its bones go back to rest)
			}
			Apply(scene, animator, pose);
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

	bool HasMotion(const AnimatorComponent& animator, const std::string& name)
	{
		if (const AnimatorBlendTree* tree = FindTree(animator, name))
		{
			for (const AnimatorBlendTree::Entry& entry : tree->Clips) if (FindClip(animator, entry.Clip)) return true;
			return false;
		}
		return FindClip(animator, name) != nullptr;
	}

	float MotionLength(const AnimatorComponent& animator, const std::string& name)
	{
		if (const AnimatorBlendTree* tree = FindTree(animator, name))
		{
			const std::vector<float> weights = WeightsNow(animator, *tree);
			float length = 0.0f, total = 0.0f;
			for (size_t i = 0; i < weights.size(); ++i)
			{
				const ModelAnimation* clip = weights[i] > 0.0f ? FindClip(animator, tree->Clips[i].Clip) : nullptr;
				if (!clip) continue;
				length += clip->Duration * weights[i];
				total += weights[i];
			}
			return total > 0.0f ? length / total : 0.0f;
		}
		const ModelAnimation* clip = FindClip(animator, name);
		return clip ? clip->Duration : 0.0f;
	}

	std::vector<float> BlendWeights(const AnimatorBlendTree& tree, float x, float y)
	{
		const size_t count = tree.Clips.size();
		std::vector<float> weights(count, 0.0f);
		if (count == 0) return weights;
		if (tree.ParameterY.empty())
		{
			// Along one parameter: the two clips around it.
			std::vector<size_t> order(count);
			for (size_t i = 0; i < count; ++i) order[i] = i;
			std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return tree.Clips[a].X < tree.Clips[b].X; });
			if (x <= tree.Clips[order.front()].X) { weights[order.front()] = 1.0f; return weights; }
			for (size_t i = 1; i < count; ++i)
			{
				const float a = tree.Clips[order[i - 1]].X, b = tree.Clips[order[i]].X;
				if (x > b) continue;
				const float t = b - a > 1e-6f ? (x - a) / (b - a) : 1.0f;
				weights[order[i - 1]] = 1.0f - t;
				weights[order[i]] = t;
				return weights;
			}
			weights[order.back()] = 1.0f;
			return weights;
		}
		// In the plane of two parameters (walking in every direction): each clip is full at its own
		// point and fades out towards every other clip's (gradient band interpolation).
		const glm::vec2 p(x, y);
		float total = 0.0f;
		for (size_t i = 0; i < count; ++i)
		{
			const glm::vec2 at(tree.Clips[i].X, tree.Clips[i].Y);
			float weight = 1.0f;
			for (size_t j = 0; j < count; ++j)
			{
				const glm::vec2 to = glm::vec2(tree.Clips[j].X, tree.Clips[j].Y) - at;
				const float length2 = glm::dot(to, to);
				if (j == i || length2 < 1e-10f) continue;
				weight = std::min(weight, std::clamp(1.0f - glm::dot(p - at, to) / length2, 0.0f, 1.0f));
			}
			weights[i] = weight;
			total += weight;
		}
		if (total > 1e-6f) for (float& weight : weights) weight /= total;
		else weights[0] = 1.0f;
		return weights;
	}

	void Sample(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& clip, float time)
	{
		Pose pose(animator.Nodes.size());
		AddClip(pose, clip, time, 1.0f);
		Apply(scene, animator, pose);
	}

	void SampleBlend(Scene& scene, const AnimatorComponent& animator, const ModelAnimation& from, float fromTime,
		const ModelAnimation& to, float toTime, float weight)
	{
		Pose a(animator.Nodes.size()), b(animator.Nodes.size());
		AddClip(a, from, fromTime, 1.0f);
		AddClip(b, to, toTime, 1.0f);
		Mix(a, b, weight);
		Apply(scene, animator, a);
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
