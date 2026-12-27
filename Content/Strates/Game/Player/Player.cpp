#include "Player.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		constexpr float kWalkSpeed = 4.6f, kRunSpeed = 7.0f, kFlySpeed = 14.0f, kSwimSpeed = 2.8f;
		constexpr float kGravity = 27.0f, kJumpSpeed = 8.4f, kMostFall = 48.0f;

		// Towards a value, quickly at first; the same at any frame rate.
		float Ease(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
	}

	glm::vec3 Player::Forward() const
	{
		return { -std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), -std::cos(Yaw) * std::cos(Pitch) };
	}

	void Player::Update(World& world, const PlayerIntent& intent, float dt)
	{
		Yaw = std::remainder(Yaw + intent.Turn.x, 6.2831853f);
		Pitch = std::clamp(Pitch + intent.Turn.y, -1.55f, 1.55f);
		if (intent.ToggleFlight) { Flying = !Flying; m_Body.Velocity.y = 0.0f; }
		Walk(world, intent, dt);
		Work(world, intent, dt);
	}

	void Player::Walk(const World& world, const PlayerIntent& intent, float dt)
	{
		glm::vec2 walk = intent.Walk;
		if (glm::dot(walk, walk) > 1.0f) walk = glm::normalize(walk);
		const glm::vec3 right(std::cos(Yaw), 0.0f, -std::sin(Yaw)), ahead(-std::sin(Yaw), 0.0f, -std::cos(Yaw));
		const bool swimming = m_Body.InFluid() && !Flying;
		const float speed = Flying ? kFlySpeed * (intent.Run ? 2.0f : 1.0f) : swimming ? kSwimSpeed : (intent.Run ? kRunSpeed : kWalkSpeed) * Pace;
		const glm::vec3 wanted = (right * walk.x + ahead * walk.y) * speed;

		glm::vec3& velocity = m_Body.Velocity;
		const float grip = Flying ? 8.0f : m_Body.OnGround() ? 16.0f : swimming ? 6.0f : 4.0f;
		velocity.x = Ease(velocity.x, wanted.x, grip, dt);
		velocity.z = Ease(velocity.z, wanted.z, grip, dt);

		if (Flying) velocity.y = Ease(velocity.y, (float(intent.Jump) - float(intent.Dive)) * speed * 0.8f, 10.0f, dt);
		else if (swimming) velocity.y = Ease(velocity.y, intent.Jump ? 3.6f : intent.Dive ? -3.6f : -0.9f, 5.0f, dt);
		else
		{
			if (intent.Jump && m_Body.OnGround()) velocity.y = kJumpSpeed;
			velocity.y = std::max(velocity.y - kGravity * dt, -kMostFall);
		}
		const float fall = -velocity.y;
		m_Body.Move(world, dt);
		if (!Flying && !swimming && m_Body.OnGround()) m_Vitals.Land(fall);
		// Out of the water onto the bank.
		if (swimming && intent.Jump && !m_Body.InFluid()) velocity.y = std::max(velocity.y, 6.0f);
	}

	void Player::Work(World& world, const PlayerIntent& intent, float dt)
	{
		m_Target = CastBlockRay(world, Eye(), Forward(), kReach);
		m_UseWait = std::max(0.0f, m_UseWait - dt);
		m_BreakWait = std::max(0.0f, m_BreakWait - dt);

		// ---- Breaking: the same block, held long enough ----
		if (!intent.Break || !m_Target.Hit || m_Target.Block != m_Breaking) m_BreakProgress = 0.0f;
		if (intent.Break && m_Target.Hit && m_BreakWait <= 0.0f)
		{
			m_Breaking = m_Target.Block;
			const Block& block = world.BlockAt(m_Target.Block);
			if (block.Hardness() >= 0.0f && !(Keeps && Keeps(m_Target.Block)))
			{
				const ItemStack& held = m_Bag.Held();
				const float tool = held.Empty() ? 1.0f : held.What->BreakingSpeed(block);
				m_BreakProgress += dt * tool * DigSpeed / std::max(block.Hardness(), 0.01f);
				if (m_BreakProgress >= 1.0f)
				{
					const bool wasted = held.Empty() ? block.Grade() > 0 : !held.What->Harvests(block);
					world.Break(m_Target.Block, wasted);
					m_Bag.WearOut(m_Bag.Selected());
					m_BreakProgress = 0.0f;
					m_BreakWait = 0.12f;
					m_Target = CastBlockRay(world, Eye(), Forward(), kReach);
				}
			}
		}

		// ---- Using what is held ----
		const bool pressed = intent.Use && !m_Using;
		m_Using = intent.Use;
		if (!intent.Use) m_UseWait = 0.0f;
		else if (const Station station = m_Target.Hit ? world.BlockAt(m_Target.Block).GetStation() : Station::Hand; station != Station::Hand && !intent.Dive)
		{
			if (pressed) { m_Opened = station; m_OpenedAt = m_Target.Block; }   // sinking down (Dive) builds against it instead
			m_UseWait = 0.22f;
		}
		else if (m_UseWait <= 0.0f && !m_Bag.Held().Empty())
		{
			m_UseWait = 0.22f;
			UseContext context{ world, m_Target, m_Body.Low(), m_Body.High(), &m_Vitals, &m_Bag, &Worn, {} };
			if (m_Bag.Held().What->Use(context)) m_Bag.TakeOne(m_Bag.Selected());
			if (!context.Called.empty()) m_Called = context.Called;
		}
	}
}
