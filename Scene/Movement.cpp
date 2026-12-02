#include "Movement.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Components.h"
#include "Physics.h"
#include "Spline.h"

namespace TNgine::Movement
{
	namespace
	{
		void SetWorldPosition(Scene& scene, Entity entity, const glm::vec3& world)
		{
			TransformComponent& transform = entity.GetTransform();
			if (Entity parent = entity.GetParent()) transform.Position = glm::vec3(glm::inverse(scene.GetWorldMatrix(parent)) * glm::vec4(world, 1.0f));
			else transform.Position = world;
		}

		glm::vec3 Forward(Scene& scene, Entity entity)
		{
			const glm::vec3 axis(scene.GetWorldMatrix(entity) * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f));
			const float length = glm::length(axis);
			return length > 1e-6f ? axis / length : glm::vec3(0.0f, 0.0f, -1.0f);
		}

		// The entity at the top of its hierarchy (a character and everything it carries).
		Entity Top(Entity entity)
		{
			while (Entity parent = entity.GetParent()) entity = parent;
			return entity;
		}
	}

	void Begin(Scene& scene)
	{
		for (auto [handle, projectile] : scene.View<ProjectileMovementComponent>().each())
		{
			projectile.Velocity = Forward(scene, scene.Wrap(handle)) * projectile.InitialSpeed;
			projectile.Age = 0.0f;
			projectile.Stopped = false;
		}
		for (auto [handle, trail] : scene.View<TrailComponent>().each()) trail.Points.clear();
		for (auto [handle, arm] : scene.View<SpringArmComponent>().each()) arm.Started = false;
		for (auto [handle, follower] : scene.View<SplineFollowerComponent>().each())
		{
			follower.Started = false;
			follower.Finished = false;
		}
		for (auto [handle, force] : scene.View<RadialForceComponent>().each())
		{
			force.Timer = 0.0f;
			force.Fired = 0;
			force.FireRequested = force.FireOnStart;
		}
	}

	void Update(Scene& scene, float dt)
	{
		// ---- Rotating movement ----
		for (auto [handle, rotating] : scene.View<RotatingMovementComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			TransformComponent& transform = entity.GetTransform();
			const glm::quat spin(glm::radians(rotating.RotationRate * dt));
			const glm::quat current = transform.GetRotationQuat();
			transform.Rotation = glm::eulerAngles(glm::normalize(rotating.LocalSpace ? current * spin : spin * current));
		}

		// ---- Projectile movement ----
		std::vector<Entity> expired;
		for (auto [handle, projectile] : scene.View<ProjectileMovementComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			projectile.Age += dt;
			if (projectile.Lifetime > 0.0f && projectile.Age >= projectile.Lifetime) { expired.push_back(entity); continue; }
			if (projectile.Stopped) continue;

			projectile.Velocity.y -= 9.81f * projectile.GravityScale * dt;
			if (projectile.MaxSpeed > 0.0f && glm::length(projectile.Velocity) > projectile.MaxSpeed) projectile.Velocity = glm::normalize(projectile.Velocity) * projectile.MaxSpeed;
			glm::vec3 position = scene.GetWorldPosition(entity);
			glm::vec3 move = projectile.Velocity * dt;
			// Swept along its path (a few bounces per frame at most): what it hits, it bounces off or sticks in.
			for (int bounce = 0; bounce < 3; ++bounce)
			{
				const float distance = glm::length(move);
				if (distance < 1e-6f) break;
				Physics::RaycastHit hit;
				if (!Physics::Raycast(scene, position, move, distance + projectile.Radius, hit, false, Top(entity)))
				{
					position += move;
					break;
				}
				const float travel = std::max(hit.Distance - projectile.Radius, 0.0f);
				position += move / distance * travel;
				projectile.HitCount++;
				if (!projectile.ShouldBounce)
				{
					projectile.Velocity = glm::vec3(0.0f);
					projectile.Stopped = true;
					break;
				}
				// Bounced: the speed into the surface reversed (times Bounciness), the rest slowed by friction.
				const glm::vec3 into = hit.Normal * glm::dot(projectile.Velocity, hit.Normal);
				const glm::vec3 along = projectile.Velocity - into;
				projectile.Velocity = along * (1.0f - std::clamp(projectile.Friction, 0.0f, 1.0f)) - into * std::clamp(projectile.Bounciness, 0.0f, 1.0f);
				if (glm::length(projectile.Velocity) < projectile.StopSpeed)
				{
					projectile.Velocity = glm::vec3(0.0f);
					projectile.Stopped = true;
					break;
				}
				const float left = (distance - travel) / distance;
				move = projectile.Velocity * dt * left;
				position += hit.Normal * 0.002f;   // off the surface
			}
			SetWorldPosition(scene, entity, position);
			if (projectile.RotationFollowsVelocity && glm::length(projectile.Velocity) > 1e-3f)
			{
				// Forward (-Z) along the velocity: yaw, then pitch.
				const glm::vec3 v = glm::normalize(projectile.Velocity);
				entity.GetTransform().Rotation = glm::vec3(std::asin(std::clamp(v.y, -1.0f, 1.0f)), std::atan2(-v.x, -v.z), 0.0f);
			}
		}
		for (Entity entity : expired) scene.DestroyEntity(entity);

		// ---- Spline followers ----
		for (auto [handle, follower] : scene.View<SplineFollowerComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity) || !follower.Spline) continue;
			Entity splineEntity = scene.FindEntityByUUID(follower.Spline);
			const auto* spline = splineEntity ? splineEntity.TryGetComponent<SplineComponent>() : nullptr;
			if (!spline || Spline::SegmentCount(*spline) == 0) continue;
			const float length = Spline::Length(*spline);
			if (!follower.Started)
			{
				follower.Started = true;
				follower.Distance = std::clamp(follower.StartDistance, 0.0f, length);
				follower.Direction = 1.0f;
			}
			if (!follower.Finished)
			{
				follower.Distance += follower.Speed * follower.Direction * dt;
				switch (follower.Repeat)
				{
				case SplineFollowerComponent::Mode::Loop:
					follower.Distance = length > 1e-4f ? std::fmod(follower.Distance, length) : 0.0f;
					if (follower.Distance < 0.0f) follower.Distance += length;
					break;
				case SplineFollowerComponent::Mode::PingPong:
					if (follower.Distance > length) { follower.Distance = 2.0f * length - follower.Distance; follower.Direction = -1.0f; }
					if (follower.Distance < 0.0f) { follower.Distance = -follower.Distance; follower.Direction = 1.0f; }
					follower.Distance = std::clamp(follower.Distance, 0.0f, length);
					break;
				case SplineFollowerComponent::Mode::Once:
					if (follower.Distance >= length || follower.Distance <= 0.0f) { follower.Distance = std::clamp(follower.Distance, 0.0f, length); follower.Finished = true; }
					break;
				}
			}
			const float t = Spline::ParameterAtDistance(*spline, follower.Distance);
			const glm::mat4 world = scene.GetWorldMatrix(splineEntity);
			SetWorldPosition(scene, entity, glm::vec3(world * glm::vec4(Spline::Evaluate(*spline, t), 1.0f)));
			if (follower.OrientToPath)
			{
				glm::vec3 along = glm::vec3(world * glm::vec4(Spline::Tangent(*spline, t), 0.0f)) * follower.Direction;
				if (glm::length(along) > 1e-5f)
				{
					along = glm::normalize(along);
					entity.GetTransform().Rotation = glm::vec3(std::asin(std::clamp(along.y, -1.0f, 1.0f)), std::atan2(-along.x, -along.z), 0.0f);
				}
			}
		}

		// ---- Radial forces: blasts and steady pushes on the dynamic rigidbodies around ----
		for (auto [handle, force] : scene.View<RadialForceComponent>().each())
		{
			Entity source = scene.Wrap(handle);
			if (!scene.IsActive(source)) continue;
			if (force.RepeatInterval > 0.0f)
			{
				force.Timer += dt;
				if (force.Timer >= force.RepeatInterval) { force.Timer = 0.0f; force.FireRequested = true; }
			}
			const bool blast = force.FireRequested;
			force.FireRequested = false;
			if (!blast && force.ForceStrength == 0.0f) continue;
			if (blast) ++force.Fired;
			const glm::vec3 center = scene.GetWorldPosition(source);
			const float radius = std::max(force.Radius, 0.01f);
			for (auto [bodyHandle, body] : scene.View<RigidbodyComponent>().each())
			{
				if (body.Type != BodyType::Dynamic || bodyHandle == handle || !scene.IsActive(scene.Wrap(bodyHandle))) continue;
				const glm::vec3 offset = scene.GetWorldPosition(scene.Wrap(bodyHandle)) - center;
				const float distance = glm::length(offset);
				if (distance > radius) continue;
				const float scale = force.Decay == RadialForceComponent::Falloff::Linear ? 1.0f - distance / radius : 1.0f;
				const glm::vec3 direction = distance > 1e-4f ? offset / distance : glm::vec3(0.0f, 1.0f, 0.0f);
				if (blast)
				{
					const glm::vec3 lifted = glm::normalize(direction + glm::vec3(0.0f, std::max(force.UpwardBias, 0.0f), 0.0f));
					const float speed = force.ImpulseStrength * scale / (force.VelocityChange ? 1.0f : std::max(body.Mass, 0.01f));
					body.Velocity += lifted * speed;
				}
				if (force.ForceStrength != 0.0f) body.Force += direction * (force.ForceStrength * scale);
			}
		}

		// ---- Trails: points age and go; a new one each time the head has moved far enough ----
		for (auto [handle, trail] : scene.View<TrailComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			for (TrailComponent::Point& point : trail.Points) point.Age += dt;
			const float lifetime = std::max(trail.Lifetime, 0.01f);
			trail.Points.erase(trail.Points.begin(), std::find_if(trail.Points.begin(), trail.Points.end(), [&](const TrailComponent::Point& p) { return p.Age < lifetime; }));
			if (!trail.Emitting || !scene.IsActive(entity)) continue;
			const glm::vec3 head(scene.GetWorldMatrix(entity) * glm::vec4(trail.Offset, 1.0f));
			const size_t n = trail.Points.size();
			// The newest point follows the head until it is MinDistance from the one before; then it
			// stays, and a new one follows.
			if (n >= 2 && glm::length(trail.Points[n - 1].Position - trail.Points[n - 2].Position) < std::max(trail.MinDistance, 0.001f))
			{
				trail.Points.back() = { head, 0.0f };
			}
			else if (n == 0 || glm::length(head - trail.Points.back().Position) > 1e-4f)
			{
				trail.Points.push_back({ head, 0.0f });
			}
			if (trail.Points.size() > 512) trail.Points.erase(trail.Points.begin(), trail.Points.begin() + static_cast<long>(trail.Points.size() - 512));
		}
	}

	void UpdateSpringArms(Scene& scene, float dt)
	{
		for (auto [handle, arm] : scene.View<SpringArmComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			const glm::mat4 world = scene.GetWorldMatrix(entity);
			const glm::mat3 axes(glm::normalize(glm::vec3(world[0])), glm::normalize(glm::vec3(world[1])), glm::normalize(glm::vec3(world[2])));
			const glm::vec3 origin = glm::vec3(world[3]) + arm.TargetOffset;
			const glm::vec3 back = axes[2];   // behind the arm (+Z: it looks along -Z)
			float length = std::max(arm.TargetArmLength, 0.0f);

			// Walls in the way pull the end in (the camera stays on this side of them).
			if (arm.DoCollisionTest && length > 0.0f)
			{
				const glm::vec3 wanted = back * length + axes * arm.SocketOffset;
				const float reach = glm::length(wanted);
				Physics::RaycastHit hit;
				if (reach > 1e-4f && Physics::Raycast(scene, origin, wanted, reach + arm.ProbeSize, hit, false, Top(entity)))
				{
					length *= std::clamp((hit.Distance - arm.ProbeSize) / reach, 0.0f, 1.0f);
				}
			}
			// Lag: the length grows back smoothly (it snaps in at once: never through a wall).
			if (!arm.Started || length < arm.CurrentLength || !arm.EnableLag) arm.CurrentLength = length;
			else arm.CurrentLength += (length - arm.CurrentLength) * std::min(1.0f, arm.LagSpeed * dt);
			arm.Started = true;

			const glm::vec3 end = origin + (back * std::max(arm.TargetArmLength, 0.0f) + axes * arm.SocketOffset) *
				(arm.TargetArmLength > 1e-4f ? arm.CurrentLength / arm.TargetArmLength : 0.0f);
			for (entt::entity child : entity.GetChildren())
			{
				Entity attached = scene.Wrap(child);
				SetWorldPosition(scene, attached, end);
				attached.GetTransform().Rotation = glm::vec3(0.0f);   // looks along the arm, at what it holds
			}
		}
	}
}
