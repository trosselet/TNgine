#include "Player.h"

#include <Game/Items/Rune.h>

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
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
		m_Bag.Widen(Inventory::kSlots + (Packs() ? Packs()->More() : 0));
		if (intent.ToggleFlight) { Flying = !Flying; m_Body.Velocity.y = 0.0f; }
		m_Lean *= std::exp(-9.0f * dt);
		if (m_Vitals.Hurting() <= 0.0f) m_BlowSide = glm::vec2(0.0f);
		m_Stagger = std::max(0.0f, m_Stagger - dt);
		const bool crouches = intent.Dive && !Flying && !Seated && !Carried && !Riding() && !m_Hook.On && !m_Body.InFluid() && (m_Body.OnGround() || m_Low > 0.5f);
		m_Low = Ease(m_Low, crouches ? 1.0f : 0.0f, 14.0f, dt);
		m_Body.Careful = crouches && m_Stagger <= 0.0f;   // a blow still throws it over
		if (!Seated && !Carried) Walk(world, intent, dt);
		Work(world, intent, dt);
	}

	bool Player::Ride(const World& world, float saddle, bool sure)
	{
		Body after = m_Body;
		after.Height = Body().Height + saddle;
		if (saddle > 0.0f && after.Overlaps(world, after.Position)) return false;
		m_Body.Height = after.Height;
		m_EyeLag += saddle - m_Saddle;   // the eye gets there gently
		m_Saddle = saddle;
		m_Sure = sure;
		return true;
	}

	void Player::Walk(const World& world, const PlayerIntent& intent, float dt)
	{
		glm::vec2 walk = intent.Walk;
		if (glm::dot(walk, walk) > 1.0f) walk = glm::normalize(walk);
		const glm::vec3 right(std::cos(Yaw), 0.0f, -std::sin(Yaw)), ahead(-std::sin(Yaw), 0.0f, -std::cos(Yaw));
		const bool swimming = m_Body.InFluid() && !Flying;
		const float speed = Flying ? kFlySpeed * (intent.Run ? 2.0f : 1.0f) : swimming ? kSwimSpeed * (1.0f + Helped.Swims) * (Riding() ? 2.0f : 1.0f) : (intent.Run ? kRunSpeed : kWalkSpeed) * Pace * (Riding() ? 1.7f : 1.0f) * (m_Guard > 0.0f ? 0.55f : 1.0f) * (m_Body.Careful && m_Body.OnGround() ? intent.Run ? 0.26f : 0.42f : 1.0f);   // running changes nothing to that
		glm::vec3 wanted = (right * walk.x + ahead * walk.y) * speed;
		if (!Flying) wanted += FluidBlock::Current(world, BlockAt(m_Body.Position + glm::vec3(0.0f, 0.1f, 0.0f))) * 1.7f;   // carried along

		glm::vec3& velocity = m_Body.Velocity;
		const float grip = m_Soaring || m_Hook.On ? 0.0f : m_Stagger > 0.0f && !swimming ? 1.2f : Flying ? 8.0f : m_Body.OnGround() ? 16.0f : swimming ? 6.0f : 4.0f;
		velocity.x = Ease(velocity.x, wanted.x, grip, dt);
		velocity.z = Ease(velocity.z, wanted.z, grip, dt);

		if (Flying) velocity.y = Ease(velocity.y, (float(intent.Jump) - float(intent.Dive)) * speed * 0.8f, 10.0f, dt);
		else if (m_Hook.On) Hang(intent, dt);
		else if (swimming) velocity.y = Ease(velocity.y, (intent.Jump ? 3.6f : intent.Dive ? -3.6f : -0.9f) * (intent.Jump || intent.Dive ? 1.0f + 0.6f * Helped.Swims : 1.0f), 5.0f, dt);
		else
		{
			if (intent.Jump && m_Body.OnGround() && velocity.y < kJumpSpeed) velocity.y = Riding() ? m_Sure ? 13.0f : 11.0f : kJumpSpeed;
			velocity.y = std::max(velocity.y - kGravity * dt, -kMostFall);
			if ((Glides || Helped.Glides) && intent.Jump && velocity.y < -2.4f) velocity.y = Ease(velocity.y, -2.4f, 9.0f, dt);
			if (!Riding() && (world.TraitsAt(BlockAt(m_Body.Position + glm::vec3(0.0f, 0.1f, 0.0f))).Climbs || world.TraitsAt(BlockAt(m_Body.Position + glm::vec3(0.0f, 1.0f, 0.0f))).Climbs))
			{
				const bool against = glm::length(wanted) > 0.5f && m_Body.Overlaps(world, m_Body.Position + glm::normalize(wanted) * 0.15f);
				velocity.y = intent.Jump || against ? 3.6f : intent.Dive ? 0.0f : std::max(velocity.y, -2.6f);
			}
			if (!Riding()) Soar(world, intent, ahead, walk.y > 0.1f, dt);
			float below = 0.0f;
			if (const BlockTraits* draft = intent.Dive ? nullptr : Draft(world, below); draft && draft->Blows) velocity.y = Ease(velocity.y, 10.0f * (1.0f - below / float(draft->Lifts)) + 2.0f, 12.0f, dt);
			const bool opens = !m_Soaring;
			m_Soaring = !Riding() && Sails() && intent.Jump && !m_Body.OnGround() && (m_Soaring || velocity.y < -1.0f);
			if (m_Soaring && opens) m_WingPace = glm::length(velocity);
			if (m_Soaring) Fly(world, *Sails(), dt);
		}
		if (Flying || swimming || m_Hook.On) m_Soaring = false;
		m_JumpHeld = intent.Jump;
		m_DiveHeld = intent.Dive;
		const float fall = -velocity.y;
		m_Body.Move(world, dt);
		m_EyeLag = Ease(m_EyeLag + m_Body.TakeClimbed(), 0.0f, 12.0f, dt);
		// Long legs step over what stops others.
		if (Riding() && m_Body.OnGround() && glm::length(wanted) > 1.0f && glm::length(glm::vec2(velocity.x, velocity.z)) < glm::length(wanted) * 0.3f && m_Blocked++ > 2) { velocity.y = 9.0f; m_Blocked = 0; }
		const BlockTraits& under = world.TraitsAt(BlockAt(m_Body.Position - glm::vec3(0.0f, 0.1f, 0.0f)));
		if (!Flying && !swimming && m_Body.OnGround() && under.Springs && !intent.Dive && fall > 3.0f)
		{
			velocity.y = intent.Jump ? 19.0f : fall * 0.6f;
			if (Heard) Heard(Sound::Throw, m_Body.Position);
		}
		else if (!Flying && !swimming && m_Body.OnGround() && fall > 7.0f) Shake({ 0.0f, -std::min(0.10f, (fall - 7.0f) * 0.008f) });
		if (!Flying && !swimming && m_Body.OnGround() && !under.Springs) m_Vitals.Land(m_Sure ? 0.0f : Riding() ? fall * 0.6f : fall);
		// Steps, and the water it goes into.
		m_Stride += m_Body.OnGround() && !Flying ? glm::length(glm::vec2(velocity.x, velocity.z)) * dt : 0.0f;
		if (m_Stride > 2.1f)
		{
			m_Stride = 0.0f;
			if (Heard) Heard(StepOn(world.BlockAt(BlockAt(m_Body.Position - glm::vec3(0.0f, 0.1f, 0.0f))).GetMatter()), m_Body.Position);
		}
		if (m_Body.InFluid() && !m_Wet && fall > 2.0f && Heard) Heard(Sound::Splash, m_Body.Position);
		m_Wet = m_Body.InFluid();
		// Out of the water onto the bank.
		if (swimming && intent.Jump && !m_Body.InFluid()) velocity.y = std::max(velocity.y, 6.0f);
	}

	void Player::Soar(const World& world, const PlayerIntent& intent, const glm::vec3& ahead, bool pushing, float dt)
	{
		glm::vec3& velocity = m_Body.Velocity;
		m_SlipWait = std::max(0.0f, m_SlipWait - dt);
		if (m_Body.OnGround()) { m_Leapt = 0; return; }
		if (intent.Jump && !m_JumpHeld && m_Leapt < Helped.Leaps)
		{
			++m_Leapt;
			velocity.y = kJumpSpeed;
			if (Heard) Heard(Sound::Throw, m_Body.Position);
		}
		if (Helped.Slips && intent.Dive && !m_DiveHeld && m_SlipWait <= 0.0f)
		{
			m_SlipWait = 1.0f;
			velocity = ahead * 17.0f + glm::vec3(0.0f, 2.5f, 0.0f);
			if (Heard) Heard(Sound::Throw, m_Body.Position);
		}
		if (Helped.Climbs && intent.Jump && pushing && velocity.y < 3.2f && m_Body.Overlaps(world, m_Body.Position + ahead * 0.12f)) velocity.y = 3.2f;
	}

	void Player::Hang(const PlayerIntent& intent, float dt)
	{
		const glm::vec3 gap = m_Hook.At - (m_Body.Position + glm::vec3(0.0f, 1.0f, 0.0f));
		const float far = glm::length(gap);
		glm::vec3& velocity = m_Body.Velocity;
		if (intent.Jump && !m_JumpHeld)   // lets go with a leap
		{
			m_Hook.On = false;
			velocity.y = std::max(velocity.y, 0.0f) * 0.5f + kJumpSpeed;
			return;
		}
		const glm::vec3 wanted = gap / std::max(far, 0.01f) * std::min(m_Hook.Pull, far * 5.0f);
		velocity = { Ease(velocity.x, wanted.x, 7.0f, dt), Ease(velocity.y, wanted.y, 7.0f, dt), Ease(velocity.z, wanted.z, 7.0f, dt) };
	}

	void Player::Shove(const glm::vec3& from, float harm)
	{
		if (Flying) return;
		glm::vec3 away = m_Body.Position - from;
		away.y = 0.0f;
		if (glm::dot(away, away) < 1e-4f) away = -glm::vec3(-std::sin(Yaw), 0.0f, -std::cos(Yaw));
		away = glm::normalize(away);
		const glm::vec3 right(std::cos(Yaw), 0.0f, -std::sin(Yaw)), ahead(-std::sin(Yaw), 0.0f, -std::cos(Yaw));
		m_BlowSide = { -glm::dot(away, right), -glm::dot(away, ahead) };
		const float hard = glm::clamp(harm / 20.0f, 0.15f, 1.0f);
		Shake({ -m_BlowSide.x * (0.03f + 0.07f * hard), m_BlowSide.y * (0.02f + 0.06f * hard) });
		if (Seated || Carried || m_Hook.On) return;
		m_Stagger = 0.12f + 0.16f * hard;
		const float push = 3.5f + 5.0f * hard;
		m_Body.Velocity.x = away.x * push;
		m_Body.Velocity.z = away.z * push;
		if (!m_Body.InFluid()) m_Body.Velocity.y = std::max(m_Body.Velocity.y, 2.0f + 2.5f * hard);
	}

	void Player::Fly(const World& world, const Strates::Wing& wing, float dt)
	{
		// Speed is bought with height, and height with speed; the air keeps a share each time.
		glm::vec3& velocity = m_Body.Velocity;
		velocity.y += kGravity * dt;   // the wing carries
		const glm::vec3 toward = Forward();
		float& pace = m_WingPace;
		pace = std::min(pace, glm::length(velocity) + 7.0f);   // stopped by a wall
		pace = std::clamp(pace + (-toward.y * 20.0f + wing.Thrust() - 0.022f * pace * pace) * dt, 3.0f, 32.0f);
		glm::vec3 wanted = toward * pace;
		wanted.y -= wing.Sink() + std::max(0.0f, 9.0f - pace) * 0.9f;   // too slow, it sinks
		float below = 0.0f;
		if (const BlockTraits* draft = Draft(world, below)) wanted.y += 9.0f * (1.0f - below / float(draft->Lifts));
		for (int axis = 0; axis < 3; ++axis) velocity[axis] = Ease(velocity[axis], wanted[axis], 5.0f, dt);
	}

	const BlockTraits* Player::Draft(const World& world, float& below) const
	{
		constexpr int kMostLift = 24;
		const glm::ivec3 feet = BlockAt(m_Body.Position + glm::vec3(0.0f, 0.01f, 0.0f));
		for (int down = 1; down <= kMostLift; ++down)
		{
			const BlockTraits& there = world.TraitsAt(feet - glm::ivec3(0, down, 0));
			if (there.Lifts >= down) { below = m_Body.Position.y - float(feet.y - down + 1); return &there; }
			if (there.Solid || there.Fluid) return nullptr;
		}
		return nullptr;
	}

	void Player::BreakAround(World& world)
	{
		while (!m_Around.empty())
		{
			const glm::ivec3 at = m_Around.back();
			m_Around.pop_back();
			const ItemStack& held = m_Bag.Held();
			const Block& block = world.BlockAt(at);
			// Only what it is made for; never what is of use, nor what holds something.
			if (held.Empty() || held.What->Wide() == 0 || block.Hardness() < 0.0f || held.What->BreakingSpeed(block) <= 1.0f || !held.What->Harvests(block)
				|| block.Usable() || block.GetStation() != Station::Hand || (Keeps && Keeps(at))) continue;
			world.Break(at);
			m_Bag.WearOut(m_Bag.Selected());
			return;
		}
	}

	void Player::Work(World& world, const PlayerIntent& intent, float dt)
	{
		BreakAround(world);
		m_Target = CastBlockRay(world, Eye(), Forward(), kReach + Helped.Reach);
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
				const float with = held.Empty() ? 1.0f : held.What->BreakingSpeed(block), tool = with > 1.0f ? with * held.Power() * (1.0f + held.Runes().Dig) : with;
				m_BreakProgress += dt * tool * DigSpeed / std::max(block.Hardness(), 0.01f);
				if (m_BreakProgress >= 1.0f)
				{
					const bool wasted = held.Empty() ? block.Grade() > 0 : !held.What->Harvests(block);
					if (const int wide = held.Empty() || wasted || tool <= 1.0f ? 0 : held.What->Wide(); wide > 0)
					{
						// Across the face it struck.
						const glm::ivec3 out = glm::abs(FaceNormal(int(m_Target.Side))), u = out.x ? glm::ivec3(0, 1, 0) : glm::ivec3(1, 0, 0), v = out.z ? glm::ivec3(0, 1, 0) : glm::ivec3(0, 0, 1);
						for (int b = -wide; b <= wide; ++b)
							for (int a = -wide; a <= wide; ++a) if (a || b) m_Around.push_back(m_Target.Block + u * a + v * b);
					}
					world.Break(m_Target.Block, wasted);
					m_Bag.WearOut(m_Bag.Selected());
					m_BreakProgress = 0.0f;
					m_BreakWait = 0.12f;
					m_Target = CastBlockRay(world, Eye(), Forward(), kReach + Helped.Reach);
				}
			}
		}

		// ---- Using what is held ----
		const bool pressed = intent.Use && !m_Using;
		m_Using = intent.Use;
		m_Drawing = m_Drawing && m_UseWait > 0.0f;
		if (m_Hook.On)
		{
			if (intent.Use && !Flying && !Seated && m_Bag.Selected() == m_HookSlot && world.TraitsAt(m_Hook.Block).Solid) return;
			m_Hook.On = false;
		}
		m_Stoops = intent.Dive;
		if (Raise(world, intent, pressed, dt)) return;
		const float drawTime = m_Bag.Held().Empty() ? 0.0f : m_Bag.Held().What->DrawTime();
		if (drawTime <= 0.0f || m_Bag.Selected() != m_DrawnSlot) m_Drawn = 0.0f;   // put away: nothing leaves
		if (m_Drawn > 0.0f)
		{
			if (intent.Use) m_Drawn = std::min(1.0f, m_Drawn + dt / drawTime);
			else UseHeld(world, std::exchange(m_Drawn, 0.0f), true);
		}
		else if (!intent.Use) { if (!m_Drawing) m_UseWait = 0.0f; }   // as quick as one clicks, but for the sling
		else if (const Station station = m_Target.Hit ? world.BlockAt(m_Target.Block).GetStation() : Station::Hand; station != Station::Hand && !intent.Dive)
		{
			if (pressed) { m_Opened = station; m_OpenedAt = m_Target.Block; }   // sinking down (Dive) builds against it instead
			m_UseWait = 0.22f;
		}
		else if (m_Target.Hit && !intent.Dive && world.BlockAt(m_Target.Block).Usable())
		{
			if (pressed)
			{
				world.BlockAt(m_Target.Block).OnUsed(world, m_Target.Block);
				if (Heard) Heard(Sound::Build, glm::vec3(m_Target.Block) + 0.5f);
			}
			m_UseWait = 0.22f;
		}
		else if (m_UseWait <= 0.0f && !m_Bag.Held().Empty() && (pressed || m_Bag.Held().What->Repeats()))
		{
			if (drawTime > 0.0f) { m_Drawn = 0.001f; m_DrawnSlot = m_Bag.Selected(); }
			else UseHeld(world, 1.0f, pressed);
		}
	}

	int Player::ShieldSlot() const
	{
		const ItemStack& held = m_Bag.Held();
		if (held.Empty()) return -1;
		if (held.What->Guards() > 0.0f) return m_Bag.Selected();
		if (held.What->LeavesAHand()) for (int i = 0; i < Inventory::kBelt; ++i) if (!m_Bag.At(i).Empty() && m_Bag.At(i).What->Guards() > 0.0f) return i;
		return -1;
	}

	bool Player::Raise(const World& world, const PlayerIntent& intent, bool pressed, float dt)
	{
		m_GuardRest = std::max(0.0f, m_GuardRest - dt);
		m_Vitals.Shield.Share = 0.0f;
		const int slot = ShieldSlot();
		if (!intent.Use) m_HandsBusy = false;
		// The button is for a chest or a door when one looks at it.
		else if (pressed && m_Target.Hit && !intent.Dive && (world.BlockAt(m_Target.Block).GetStation() != Station::Hand || world.BlockAt(m_Target.Block).Usable())) m_HandsBusy = true;
		if (slot < 0 || !intent.Use || intent.Break || m_HandsBusy || Flying || Seated)
		{
			if (m_Guard > 0.0f) m_GuardRest = kParryRest;
			m_Guard = 0.0f;
			return false;
		}
		if (m_Guard <= 0.0f) m_GuardLate = m_GuardRest > 0.0f;   // up and down without end parries nothing
		m_Guard += dt;
		const ItemStack& shield = m_Bag.At(slot);
		m_Vitals.Shield = { std::min(0.95f, shield.What->Guards() + 0.03f * float(shield.Temper)), !m_GuardLate && m_Guard <= kParry + shield.Runes().Parry, m_Body.Position, Forward() };
		return true;
	}

	void Player::UseHeld(World& world, float drawn, bool pressed)
	{
		m_UseWait = 0.22f;
		UseContext context{ world, m_Target, m_Body.Low(), m_Body.High(), &m_Vitals, &m_Bag, &Worn };
		context.Drawn = drawn;
		context.Stoops = m_Stoops;
		context.Trinkets = &Trinkets;
		context.Suit = &Suit;
		context.Sail = &Sail;
		context.Pack = &Pack;
		context.Drunk = &Drunk;
		context.Eye = Eye();
		context.Forward = Forward();
		context.Moves = &m_Body;
		const Sound noise = m_Bag.Held().What->UseSound();
		const bool spent = m_Bag.Held().What->Use(context);
		if (spent) m_Bag.TakeOne(m_Bag.Selected());
		if (context.Thrown.Harm > 0.0f) { m_Thrown = context.Thrown; Shake({ 0.0f, 0.018f }); m_UseWait = 0.42f; m_Drawing = true; }
		if (Heard && (spent || context.Built || context.Thrown.Harm > 0.0f)) Heard(noise, m_Target.Hit ? glm::vec3(m_Target.Block) + 0.5f : Eye());
		if (!context.Called.empty()) m_Called = context.Called;
		if (!context.Given.empty()) m_Given = context.Given;
		if (!context.Launched.empty()) { m_Launched = context.Launched; m_LaunchedAt = context.LaunchedAt; }
		m_Line |= context.Line && pressed;
		if (context.Hook.On && pressed && !Flying && !Riding())
		{
			m_Hook = context.Hook;
			m_HookSlot = m_Bag.Selected();
			if (Heard) Heard(noise, m_Hook.At);
		}
		m_Whistles |= context.Whistles;
		m_Sleeps |= context.Sleeps;
		if (context.Wave.Harm > 0.0f) m_Wave = context.Wave;
		if (!context.Told.empty()) m_Told = context.Told;
		if (context.Pause > 0.0f) { m_UseWait = context.Pause; m_Drawing = true; }
	}
}
