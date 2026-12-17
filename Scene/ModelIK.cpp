// Inverse kinematics: limbs and heads adjusted after the animation (AnimatorComponent::IK).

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
		const glm::vec3 kUp(0.0f, 1.0f, 0.0f);

		// The shortest turn from one direction to another (unit vectors).
		glm::quat Between(const glm::vec3& from, const glm::vec3& to)
		{
			const float cosine = glm::dot(from, to);
			if (cosine > 0.999999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
			if (cosine < -0.999999f)
			{
				const glm::vec3 side = std::abs(from.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : kUp;
				return glm::angleAxis(3.14159265f, glm::normalize(glm::cross(from, side)));
			}
			const glm::vec3 axis = glm::cross(from, to);
			return glm::normalize(glm::quat(1.0f + cosine, axis.x, axis.y, axis.z));
		}

		glm::vec3 Direction(const glm::vec3& v, const glm::vec3& fallback)
		{
			const float length = glm::length(v);
			return length > 1e-6f ? v / length : fallback;
		}

		glm::quat RotationOf(const glm::mat4& m)
		{
			return glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])))));
		}

		// Moves bones in the world, keeping what the animation gave them (Update starts from it again).
		struct Bones
		{
			Scene& World;
			AnimatorComponent& Animator;

			glm::vec3 Position(Entity bone) const { return glm::vec3(World.GetWorldMatrix(bone)[3]); }
			glm::quat Rotation(Entity bone) const { return RotationOf(World.GetWorldMatrix(bone)); }

			void Keep(Entity bone)
			{
				const uint64 id = bone.GetUUID();
				for (const auto& kept : Animator.BeforeIK) if (kept.Bone == id) return;
				Animator.BeforeIK.push_back({ id, bone.GetTransform().Position, bone.GetTransform().Rotation });
			}
			void SetRotation(Entity bone, const glm::quat& rotation)
			{
				Keep(bone);
				const Entity parent = bone.GetParent();
				const glm::quat local = parent ? glm::inverse(Rotation(parent)) * rotation : rotation;
				bone.GetTransform().Rotation = glm::eulerAngles(glm::normalize(local));
			}
			void Turn(Entity bone, const glm::quat& turn) { SetRotation(bone, turn * Rotation(bone)); }
			void Shift(Entity bone, const glm::vec3& offset)
			{
				Keep(bone);
				const Entity parent = bone.GetParent();
				bone.GetTransform().Position += parent ? glm::vec3(glm::inverse(World.GetWorldMatrix(parent)) * glm::vec4(offset, 0.0f)) : offset;
			}

			// Bends a limb (an arm, a leg: two bones above its end) so that its end reaches a point. It
			// bends the way it already does; straight, towards `bend`. The end keeps its own rotation.
			void Reach(Entity end, const glm::vec3& target, const glm::vec3& bend)
			{
				Entity middle = end.GetParent();
				Entity root = middle ? middle.GetParent() : Entity();
				if (!root) return;
				const glm::quat endRotation = Rotation(end);
				const glm::vec3 a = Position(root), b = Position(middle), c = Position(end);
				const float upper = glm::length(b - a), lower = glm::length(c - b);
				if (upper < 1e-5f || lower < 1e-5f) return;
				const float distance = std::clamp(glm::length(target - a), std::abs(upper - lower) + 1e-3f * upper, (upper + lower) * 0.9999f);
				const glm::vec3 now = Direction(c - a, -kUp), wanted = Direction(target - a, now);
				// The side it bends to, across the line from its root to its end.
				glm::vec3 pole = (b - a) - now * glm::dot(b - a, now);
				if (glm::length(pole) < 0.02f * upper) pole = bend - now * glm::dot(bend, now);
				pole = Between(now, wanted) * Direction(pole, kUp);
				pole = Direction(pole - wanted * glm::dot(pole, wanted), kUp);
				const float cosine = std::clamp((upper * upper + distance * distance - lower * lower) / (2.0f * upper * distance), -1.0f, 1.0f);
				const glm::vec3 elbow = a + (wanted * cosine + pole * std::sqrt(1.0f - cosine * cosine)) * upper;
				Turn(root, Between((b - a) / upper, Direction(elbow - a, wanted)));
				const glm::vec3 goal = a + wanted * distance;
				Turn(middle, Between(Direction(Position(end) - Position(middle), wanted), Direction(goal - Position(middle), wanted)));
				SetRotation(end, endRotation);
			}
		};

		Entity FindBone(Scene& scene, const AnimatorComponent& animator, AnimatorIK& ik)
		{
			if (ik.BoneEntity != 0 && ik.BoneFor == ik.Bone)
			{
				if (Entity bone = scene.FindEntityByUUID(ik.BoneEntity)) return bone;
			}
			ik.BoneFor = ik.Bone;
			ik.BoneEntity = 0;
			for (uint64 id : animator.Nodes)
			{
				Entity node = scene.FindEntityByUUID(id);
				if (!node || node.GetName() != ik.Bone) continue;
				ik.BoneEntity = id;
				return node;
			}
			return {};
		}

		// How a bone is turned in the model before any animation.
		glm::quat RestRotation(const AnimatorComponent& animator, Entity root, Entity bone)
		{
			glm::quat result(1.0f, 0.0f, 0.0f, 0.0f);
			for (Entity e = bone; e && e != root; e = e.GetParent())
			{
				glm::quat local = e.GetTransform().GetRotationQuat();
				const uint64 id = e.GetUUID();
				for (size_t i = 0; i < animator.Nodes.size() && i < animator.Rest.size(); ++i)
				{
					if (animator.Nodes[i] != id) continue;
					local = animator.Rest[i].Rotation;
					break;
				}
				result = local * result;
			}
			return glm::normalize(result);
		}
	}

	void ApplyIK(Scene& scene, float dt)
	{
		bool queried = false;
		for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
		{
			if (animator.IK.empty()) continue;
			Entity self = scene.Wrap(handle);
			if (!scene.IsActive(self)) continue;
			Bones bones{ scene, animator };
			const glm::mat4 world = scene.GetWorldMatrix(self);
			const glm::quat facing = RotationOf(world);
			const glm::vec3 forward = facing * glm::vec3(0.0f, 0.0f, 1.0f);   // glTF models look along +Z
			const glm::quat still(1.0f, 0.0f, 0.0f, 0.0f);

			// ---- Feet on the ground under them ----
			Entity character = self;
			const CharacterControllerComponent* controller = nullptr;
			for (Entity e = self; e && !controller; e = e.GetParent())
			{
				controller = e.TryGetComponent<CharacterControllerComponent>();
				if (controller) character = e;
			}
			const float floor = world[3].y;
			const float quick = 1.0f - std::exp(-14.0f * dt);
			struct Foot { AnimatorIK* Ik; Entity Bone; glm::vec3 Position; float Offset; };
			std::vector<Foot> feet;
			for (AnimatorIK& ik : animator.IK)
			{
				if (ik.Does != AnimatorIK::Kind::Ground) continue;
				Entity bone = FindBone(scene, animator, ik);
				if (!bone) continue;
				const glm::vec3 position = bones.Position(bone);
				float offset = 0.0f;
				glm::vec3 normal = kUp;
				if (!controller || controller->Grounded)
				{
					if (!queried) Physics::InvalidateColliders(scene);   // things moved since the last query
					queried = true;
					Physics::RaycastHit hit;
					const float reach = std::max(ik.Distance, 0.01f);
					if (Physics::Raycast(scene, { position.x, floor + reach, position.z }, -kUp, reach * 2.0f, hit, false, character) && hit.Normal.y > 0.5f)
					{
						offset = hit.Point.y - floor;
						normal = hit.Normal;
					}
				}
				ik.Offset += (offset - ik.Offset) * quick;
				ik.Normal = Direction(glm::mix(ik.Normal, normal, quick), kUp);
				feet.push_back({ &ik, bone, position, ik.Offset * std::clamp(ik.Weight, 0.0f, 1.0f) });
			}
			if (!feet.empty())
			{
				// The body follows the lowest foot: the other leg bends.
				float lowest = feet.front().Offset;
				for (const Foot& foot : feet) lowest = std::min(lowest, foot.Offset);
				Entity hips = feet.front().Bone;
				for (int up = 0; up < 3 && hips; ++up) hips = hips.GetParent();
				if (hips && hips != self && hips != character && std::abs(lowest) > 1e-5f) bones.Shift(hips, kUp * lowest);
				for (const Foot& foot : feet)
				{
					if (std::abs(foot.Offset) < 1e-5f && std::abs(lowest) < 1e-5f && foot.Ik->Normal.y > 0.99999f) continue;   // flat ground: as animated
					bones.Reach(foot.Bone, foot.Position + kUp * foot.Offset, forward);
					bones.Turn(foot.Bone, glm::slerp(still, Between(kUp, foot.Ik->Normal), std::clamp(foot.Ik->Weight, 0.0f, 1.0f)));
				}
			}

			for (AnimatorIK& ik : animator.IK)
			{
				if (ik.Does == AnimatorIK::Kind::Ground) continue;
				Entity bone = FindBone(scene, animator, ik);
				if (!bone) continue;
				const Entity target = ik.Target ? scene.FindEntityByUUID(ik.Target) : Entity();
				const bool wanted = target && scene.IsActive(target);
				if (wanted) ik.Point = bones.Position(target);
				// A target that comes or goes: eased in and out.
				ik.Level = std::clamp(ik.Level + (wanted ? dt : -dt) / 0.3f, 0.0f, 1.0f);
				const float weight = std::clamp(ik.Weight, 0.0f, 1.0f) * ik.Level * ik.Level * (3.0f - 2.0f * ik.Level);
				if (weight <= 0.0f)
				{
					ik.Turned = false;
					continue;
				}

				// ---- A hand on something ----
				if (ik.Does == AnimatorIK::Kind::Reach)
				{
					bones.Reach(bone, glm::mix(bones.Position(bone), ik.Point, weight), -forward);   // an elbow points back
					continue;
				}

				// ---- A head turned to something, as far as a neck goes ----
				const glm::quat moved = bones.Rotation(bone) * glm::inverse(facing * RestRotation(animator, self, bone));
				const glm::vec3 looks = Direction(moved * forward, forward);
				glm::vec3 to = Direction(ik.Point - bones.Position(bone), looks);
				const float limit = std::clamp(ik.Limit, 0.0f, 175.0f);
				const float angle = glm::degrees(std::acos(std::clamp(glm::dot(forward, to), -1.0f, 1.0f)));
				if (angle > limit + 35.0f) to = looks;   // behind: let go of it
				else if (angle > limit) to = glm::angleAxis(glm::radians(limit), Direction(glm::cross(forward, to), kUp)) * forward;
				if (!ik.Turned) ik.Looks = looks;
				ik.Turned = true;
				ik.Looks = Direction(glm::mix(ik.Looks, to, 1.0f - std::exp(-8.0f * dt)), looks);
				bones.Turn(bone, glm::slerp(still, Between(looks, ik.Looks), weight));
			}
		}
	}
}
