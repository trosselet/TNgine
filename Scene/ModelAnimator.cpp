#include "ModelAnimator.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Components.h"
#include "Physics.h"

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

		// Between two keys of a curve: their values and the slopes there (Hermite).
		template<typename T> T Curve(const T& from, const T& leaving, const T& to, const T& coming, float t, float span)
		{
			const float t2 = t * t, t3 = t2 * t;
			return from * (2.0f * t3 - 3.0f * t2 + 1.0f) + leaving * (span * (t3 - 2.0f * t2 + t)) + to * (3.0f * t2 - 2.0f * t3) + coming * (span * (t3 - t2));
		}

		// A channel's value (not a linear rotation's: those go around, by slerp).
		glm::vec4 ValueAt(const ModelAnimationChannel& channel, size_t a, size_t b, float t)
		{
			const glm::vec4 &va = channel.Values[a], &vb = channel.Values[b];
			if (a == b) return va;
			if (channel.Mode == ModelAnimationChannel::Interpolation::Cubic && channel.TangentsIn.size() > b && channel.TangentsOut.size() > a)
			{
				return Curve(va, channel.TangentsOut[a], vb, channel.TangentsIn[b], t, channel.Times[b] - channel.Times[a]);
			}
			return va + (vb - va) * t;
		}

		glm::quat ToQuat(const glm::vec4& v) { return glm::quat(v.w, v.x, v.y, v.z); }

		// Root motion: the bone whose travel is the entity's, and the way from its space to the entity's.
		struct RootBone
		{
			int Node = -1;
			glm::mat3 ToEntity = glm::mat3(1.0f), FromEntity = glm::mat3(1.0f);
			glm::quat TurnToEntity = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);   // rotations only
			bool Turns = false;              // its turns around the up axis are the entity's too
		};

		glm::vec3 PositionAt(const ModelAnimationChannel& channel, float time)
		{
			size_t a, b;
			float t;
			KeysAt(channel, time, a, b, t);
			return glm::vec3(ValueAt(channel, a, b, t));
		}

		const ModelAnimationChannel* RootChannel(const ModelAnimation& clip, int node, Property property = Property::Translation)
		{
			for (const ModelAnimationChannel& channel : clip.Channels)
			{
				if (channel.Node == node && channel.Target == property && !channel.Times.empty() && channel.Values.size() >= channel.Times.size()) return &channel;
			}
			return nullptr;
		}

		// Which way a clip's root bone faces at a time, around the entity's up axis (radians).
		float FacingAt(const ModelAnimationChannel& channel, float time, const RootBone& root)
		{
			size_t a, b;
			float t;
			KeysAt(channel, time, a, b, t);
			const glm::quat rotation = channel.Mode == ModelAnimationChannel::Interpolation::Cubic
				? glm::normalize(glm::quat(ValueAt(channel, a, b, t).w, ValueAt(channel, a, b, t).x, ValueAt(channel, a, b, t).y, ValueAt(channel, a, b, t).z))
				: glm::slerp(glm::quat(channel.Values[a].w, channel.Values[a].x, channel.Values[a].y, channel.Values[a].z), glm::quat(channel.Values[b].w, channel.Values[b].x, channel.Values[b].y, channel.Values[b].z), t);
			const glm::vec3 forward = root.TurnToEntity * rotation * glm::vec3(0.0f, 0.0f, 1.0f);
			return std::atan2(forward.x, forward.z);
		}

		float Wrapped(float angle)
		{
			return angle - 6.2831853f * std::floor((angle + 3.14159265f) / 6.2831853f);
		}

		// How far a clip has turned its root bone since its start (radians, -pi..pi).
		float Turn(const ModelAnimationChannel& channel, float time, const RootBone& root)
		{
			return Wrapped(FacingAt(channel, time, root) - FacingAt(channel, 0.0f, root));
		}

		// How far along the ground a clip has taken its root bone since its start, in the entity's space.
		glm::vec3 Travel(const ModelAnimationChannel& channel, float time, const RootBone& root)
		{
			glm::vec3 travel = root.ToEntity * (PositionAt(channel, time) - PositionAt(channel, 0.0f));
			travel.y = 0.0f;
			return travel;
		}

		void AddClip(Pose& pose, const ModelAnimation& clip, float time, float weight, const RootBone* root = nullptr)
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
					const bool curved = a != b && channel.WeightTangentsOut.size() == channel.Weights.size() && channel.WeightTangentsIn.size() == channel.Weights.size();
					for (size_t i = 0; i < count; ++i)
					{
						const float from = channel.Weights[a * count + i], to = channel.Weights[b * count + i];
						const float value = curved ? Curve(from, channel.WeightTangentsOut[a * count + i], to, channel.WeightTangentsIn[b * count + i], t, channel.Times[b] - channel.Times[a]) : from + (to - from) * t;
						node.Morph[i] += (value - node.Morph[i]) * share;
					}
					continue;
				}
				if (channel.Values.size() < channel.Times.size()) continue;
				const glm::vec4 value = ValueAt(channel, a, b, t);
				const bool curved = channel.Mode == ModelAnimationChannel::Interpolation::Cubic;
				switch (channel.Target)
				{
				case Property::Translation:
				{
					glm::vec3 position(value);
					if (root && root->Node == channel.Node) position -= root->FromEntity * Travel(channel, time, *root);   // the entity goes there instead
					node.Position = glm::mix(node.Position, position, Share(node.PositionWeight, weight));
					break;
				}
				case Property::Scale: node.Scale = glm::mix(node.Scale, glm::vec3(value), Share(node.ScaleWeight, weight)); break;
				case Property::Rotation:
					if (root && root->Turns && root->Node == channel.Node)
					{
						// The turn is the entity's: the bone keeps the rest (leaning, swaying).
						const float turn = Turn(channel, time, *root);
						const glm::quat full = curved ? glm::normalize(ToQuat(value)) : glm::slerp(ToQuat(channel.Values[a]), ToQuat(channel.Values[b]), t);
						const glm::quat back = glm::inverse(root->TurnToEntity) * glm::angleAxis(-turn, glm::vec3(0.0f, 1.0f, 0.0f)) * root->TurnToEntity;
						node.Rotation = glm::slerp(node.Rotation, glm::normalize(back * full), Share(node.RotationWeight, weight));
						break;
					}
					node.Rotation = glm::slerp(node.Rotation, curved ? glm::normalize(ToQuat(value)) : glm::slerp(ToQuat(channel.Values[a]), ToQuat(channel.Values[b]), t), Share(node.RotationWeight, weight)); break;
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
		void AddMotion(const AnimatorComponent& animator, const std::string& name, const ModelAnimation* fallback, float time, float length, Pose& pose, const RootBone* root = nullptr)
		{
			if (const AnimatorBlendTree* tree = FindTree(animator, name))
			{
				const std::vector<float> weights = WeightsNow(animator, *tree);
				for (size_t i = 0; i < weights.size(); ++i)
				{
					if (weights[i] <= 0.001f) continue;
					if (const ModelAnimation* clip = FindClip(animator, tree->Clips[i].Clip)) AddClip(pose, *clip, time / std::max(length, 1e-4f) * clip->Duration, weights[i], root);
				}
				return;
			}
			const ModelAnimation* clip = FindClip(animator, name);
			if (!clip) clip = fallback;
			if (clip) AddClip(pose, *clip, time, 1.0f, root);
		}

		// What a motion moved the entity by between two points of its cycle (1: once around), in its
		// space: xyz the way, w the turn (radians).
		glm::vec4 MotionTravel(const AnimatorComponent& animator, const std::string& name, const ModelAnimation* fallback, float from, float to, const RootBone& root)
		{
			auto travel = [&](const ModelAnimation& clip)
			{
				const ModelAnimationChannel* move = RootChannel(clip, root.Node);
				const ModelAnimationChannel* turn = root.Turns ? RootChannel(clip, root.Node, Property::Rotation) : nullptr;
				if (!move && !turn) return glm::vec4(0.0f);
				// Within one cycle: the way it went, turned as it faced at the start of it.
				auto piece = [&](float a, float b)
				{
					const float facing = turn ? Turn(*turn, a * clip.Duration, root) : 0.0f;
					glm::vec3 way = move ? Travel(*move, b * clip.Duration, root) - Travel(*move, a * clip.Duration, root) : glm::vec3(0.0f);
					way = glm::angleAxis(-facing, glm::vec3(0.0f, 1.0f, 0.0f)) * way;
					const float turned = turn ? Wrapped(Turn(*turn, b * clip.Duration, root) - facing) : 0.0f;
					return glm::vec4(way, turned);
				};
				// Across the ends of the cycle, piece by piece (one round at most: a frame is short).
				const float start = std::floor(from), first = from - start, last = to - start;
				if (last >= 0.0f && last <= 1.0f) return piece(first, last);
				if (last > 1.0f) return piece(first, 1.0f) + piece(0.0f, std::min(last - 1.0f, 1.0f));
				return piece(first, 0.0f) + piece(1.0f, std::max(last + 1.0f, 0.0f));   // backwards past the start
			};
			if (const AnimatorBlendTree* tree = FindTree(animator, name))
			{
				const std::vector<float> weights = WeightsNow(animator, *tree);
				glm::vec4 sum(0.0f);
				float total = 0.0f;
				for (size_t i = 0; i < weights.size(); ++i)
				{
					const ModelAnimation* clip = weights[i] > 0.001f ? FindClip(animator, tree->Clips[i].Clip) : nullptr;
					if (!clip) continue;
					sum += travel(*clip) * weights[i];
					total += weights[i];
				}
				return total > 0.0f ? sum / total : sum;
			}
			const ModelAnimation* clip = FindClip(animator, name);
			if (!clip) clip = fallback;
			return clip ? travel(*clip) : glm::vec4(0.0f);
		}

		// The events a motion goes by between two points of its cycle. In a blend tree, those of the
		// clip with the largest share only (a walk and a run would step twice).
		void Fire(AnimatorComponent& animator, const std::string& name, const ModelAnimation* fallback, float from, float to, bool loop)
		{
			if (animator.Events.empty() || from == to) return;
			const ModelAnimation* clip = FindClip(animator, name);
			if (const AnimatorBlendTree* tree = FindTree(animator, name))
			{
				const std::vector<float> weights = WeightsNow(animator, *tree);
				const auto most = std::max_element(weights.begin(), weights.end());
				clip = most != weights.end() ? FindClip(animator, tree->Clips[static_cast<size_t>(most - weights.begin())].Clip) : nullptr;
			}
			if (!clip) clip = fallback;
			if (!clip) return;
			// A hair early, so that an event right where a frame ends is in the next one only (rounding).
			constexpr float kHair = 1e-4f;
			const bool ahead = to > from;
			const float low = ahead ? from - kHair : to + kHair, high = ahead ? to - kHair : from + kHair;
			for (const AnimatorEvent& event : animator.Events)
			{
				if (event.Clip != clip->Name || event.Name.empty()) continue;
				const float at = std::clamp(event.Time, 0.0f, 1.0f);
				const float turn = !loop ? 0.0f : ahead ? std::ceil(low - at) : std::floor(high - at);
				const float point = at + turn;
				bool passed = ahead ? point >= low && point < high : point <= high && point > low;
				if (!loop && ((ahead && to >= 1.0f && at >= high) || (!ahead && to <= 0.0f && at <= low))) passed = true;   // where it stops
				if (passed) animator.Fired.push_back(event.Name);
			}
		}

		// The bone that carries the body: the closest to the model's root among those the clips move.
		RootBone FindRoot(Scene& scene, Entity self, AnimatorComponent& animator)
		{
			RootBone root;
			if (!animator.RootMotion || !animator.Clips) return root;
			if (animator.RootNode == -2)
			{
				animator.RootNode = -1;
				int best = 1 << 30;
				for (const ModelAnimation& clip : *animator.Clips)
				{
					for (const ModelAnimationChannel& channel : clip.Channels)
					{
						if (channel.Target != Property::Translation || channel.Node < 0 || static_cast<size_t>(channel.Node) >= animator.Nodes.size()) continue;
						int depth = 0;
						for (Entity e = NodeEntity(scene, animator, static_cast<size_t>(channel.Node)); e && e != self; e = e.GetParent()) ++depth;
						if (depth > 0 && depth < best) { best = depth; animator.RootNode = channel.Node; }
					}
				}
			}
			if (animator.RootNode < 0 || static_cast<size_t>(animator.RootNode) >= animator.Nodes.size()) return root;
			Entity bone = NodeEntity(scene, animator, static_cast<size_t>(animator.RootNode));
			const Entity parent = bone ? bone.GetParent() : Entity();
			if (!parent) return root;
			root.Node = animator.RootNode;
			root.ToEntity = glm::mat3(glm::inverse(scene.GetWorldMatrix(self)) * scene.GetWorldMatrix(parent));
			root.FromEntity = glm::inverse(root.ToEntity);
			const glm::mat4 toEntity = glm::inverse(scene.GetWorldMatrix(self)) * scene.GetWorldMatrix(parent);
			root.TurnToEntity = glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(toEntity[0])), glm::normalize(glm::vec3(toEntity[1])), glm::normalize(glm::vec3(toEntity[2])))));
			root.Turns = animator.RootMotionTurns;
			return root;
		}

		// Root motion moves the entity, or the character (or body) it is the model of.
		void MoveRoot(Scene& scene, Entity self, AnimatorComponent& animator, const glm::vec4& travel)
		{
			const glm::vec3 way(travel);
			animator.RootDelta = glm::vec3(scene.GetWorldMatrix(self) * glm::vec4(way, 0.0f));
			animator.RootTurn = travel.w;
			if (glm::dot(way, way) < 1e-14f && std::abs(travel.w) < 1e-7f) return;
			Entity moved = self;
			bool character = false;
			for (Entity e = self; e; e = e.GetParent())
			{
				if (e.HasComponent<CharacterControllerComponent>()) { moved = e; character = true; break; }
				if (e.HasComponent<RigidbodyComponent>()) { moved = e; break; }
			}
			const Entity parent = moved.GetParent();
			if (character) Physics::MoveCharacter(scene, moved, animator.RootDelta);
			else moved.GetTransform().Position += parent ? glm::vec3(glm::inverse(scene.GetWorldMatrix(parent)) * glm::vec4(animator.RootDelta, 0.0f)) : animator.RootDelta;
			if (std::abs(travel.w) < 1e-7f) return;
			// Turned around the up of the entity's own space, from where its parent is.
			const glm::vec3 up = glm::normalize(glm::vec3(scene.GetWorldMatrix(self) * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));
			const glm::vec3 localUp = parent ? glm::normalize(glm::vec3(glm::inverse(scene.GetWorldMatrix(parent)) * glm::vec4(up, 0.0f))) : up;
			TransformComponent& transform = moved.GetTransform();
			transform.Rotation = glm::eulerAngles(glm::normalize(glm::angleAxis(travel.w, localUp) * transform.GetRotationQuat()));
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
			animator.BeforeIK.clear();
			animator.Fired.clear();
			animator.RootNode = -2;
			for (AnimatorIK& ik : animator.IK)
			{
				ik.Offset = ik.Level = 0.0f;
				ik.Normal = glm::vec3(0.0f, 1.0f, 0.0f);
				ik.Turned = false;
				ik.BoneEntity = 0;
			}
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
			// The bones as the animation had left them: what the IK did to them is not a pose to start from.
			for (const AnimatorComponent::KeptBone& kept : animator.BeforeIK)
			{
				Entity bone = scene.FindEntityByUUID(kept.Bone);
				if (!bone) continue;
				bone.GetTransform().Position = kept.Position;
				bone.GetTransform().Rotation = kept.Rotation;
			}
			animator.BeforeIK.clear();
			animator.Fired.clear();
			animator.RootDelta = glm::vec3(0.0f);

			bool layers = false;
			for (const AnimatorLayer& layer : animator.Layers) layers = layers || layer.Playing || layer.Level > 0.0f || layer.Applied;
			// (a state whose motion ended still waits for its transitions)
			const bool machine = !animator.States.empty() && !animator.Manual && (animator.Playing || !animator.State.empty());
			if ((!animator.Playing && !layers && !machine) || !scene.IsActive(scene.Wrap(handle))) continue;
			RememberRest(scene, animator);
			if (machine) FollowTransitions(animator);

			// ---- The motion under everything ----
			const RootBone root = FindRoot(scene, scene.Wrap(handle), animator);
			const RootBone* rooted = root.Node >= 0 ? &root : nullptr;
			glm::vec4 travel(0.0f);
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
					const float from = animator.Time / length;
					float to = from + dt * speed / length;
					if (!animator.Loops()) to = std::clamp(to, 0.0f, 1.0f);
					animator.Time = Advance(animator.Time, dt, speed, length, animator.Loops(), animator.Playing);
					Fire(animator, animator.Clip, clip, from, to, animator.Loops());
					if (rooted) travel = MotionTravel(animator, animator.Clip, clip, from, to, root);
					animator.Progress += std::abs(dt * speed) / length;
					if (!animator.Playing) animator.Progress = std::max(animator.Progress, 1.0f);
				}

				// Fading from another: both play, the new one's share grows to 1.
				const bool frozen = !animator.FadePose.empty();   // from a still pose: that fade was cut short
				bool fading = (frozen || (!animator.FadeFrom.empty() && HasMotion(animator, animator.FadeFrom))) && animator.FadeDuration > 0.0f;
				if (fading)
				{
					bool fromPlaying = true;
					glm::vec4 fadedTravel(0.0f);
					float fromLength = 1.0f;
					if (!frozen)
					{
						fromLength = Follow(animator, animator.FadeFrom, nullptr, animator.FadeFromTime, animator.FadeFromLength);
						const float from = animator.FadeFromTime / fromLength;
						float to = from + dt * animator.Speed * animator.FadeFromSpeed / fromLength;
						if (!animator.FadeFromLoop) to = std::clamp(to, 0.0f, 1.0f);
						if (rooted) fadedTravel = MotionTravel(animator, animator.FadeFrom, nullptr, from, to, root);
						animator.FadeFromTime = Advance(animator.FadeFromTime, dt, animator.Speed * animator.FadeFromSpeed, fromLength, animator.FadeFromLoop, fromPlaying);
					}
					animator.Fade = std::min(animator.Fade + dt / animator.FadeDuration, 1.0f);
					fading = animator.Fade < 1.0f;
					travel = glm::mix(fadedTravel, travel, animator.Fade);
					if (fading)
					{
						if (frozen) pose = animator.FadePose;
						else AddMotion(animator, animator.FadeFrom, nullptr, animator.FadeFromTime, fromLength, pose, rooted);
						Pose to(animator.Nodes.size());
						AddMotion(animator, animator.Clip, clip, animator.Time, length, to, rooted);
						Mix(pose, to, animator.Fade);
						animator.BasePose = pose;
					}
				}
				if (!fading)
				{
					animator.EndFade();
					AddMotion(animator, animator.Clip, clip, animator.Time, length, pose, rooted);
				}
			}

			// ---- The layers, in order ----
			for (AnimatorLayer& layer : animator.Layers)
			{
				if (!layer.Playing && layer.Level <= 0.0f && !layer.Applied) continue;
				if (!HasMotion(animator, layer.Motion)) { layer.Playing = layer.Applied = false; layer.Level = 0.0f; continue; }
				const float length = Follow(animator, layer.Motion, nullptr, layer.Time, layer.Length);
				if (layer.Playing)
				{
					const float from = layer.Time / length;
					float to = from + dt * layer.Speed / length;
					if (!layer.Loop) to = std::clamp(to, 0.0f, 1.0f);
					layer.Time = Advance(layer.Time, dt, layer.Speed, length, layer.Loop, layer.Playing);
					Fire(animator, layer.Motion, nullptr, from, to, layer.Loop);
				}
				const float step = layer.Fade > 0.0f ? dt / layer.Fade : 1.0f;
				layer.Level = std::clamp(layer.Level + (layer.Playing ? step : -step), 0.0f, 1.0f);
				const float weight = std::clamp(layer.Weight, 0.0f, 1.0f) * layer.Level;

				Pose motion(animator.Nodes.size());
				AddMotion(animator, layer.Motion, nullptr, layer.Time, length, motion, rooted);
				Pose first;
				if (layer.Additive)
				{
					first.resize(animator.Nodes.size());
					AddMotion(animator, layer.Motion, nullptr, 0.0f, length, first, rooted);
				}
				AddLayer(scene, animator, layer, motion, layer.Additive ? &first : nullptr, weight, pose);
				layer.Applied = weight > 0.0f;   // (once more at 0 when it ends: its bones go back to rest)
			}
			Apply(scene, animator, pose);
			if (rooted) MoveRoot(scene, scene.Wrap(handle), animator, travel);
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
