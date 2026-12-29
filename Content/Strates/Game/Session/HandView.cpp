#include "HandView.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Items/Inventory.h>
#include <Game/Player/Figure.h>
#include <Game/Player/Player.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace
	{
		glm::mat3 Turned(float angle, const vec3& axis) { return glm::mat3(glm::rotate(glm::mat4(1.0f), angle, axis)); }
		const vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);
	}

	void HandMotion::Update(const Player& player, bool strikes, bool uses, float dt)
	{
		const Item* held = player.Bag().Held().Empty() ? nullptr : player.Bag().Held().What;
		if (held != Held)
		{
			if ((Up -= dt * 9.0f) <= 0.0f) { Up = 0.0f; Held = held; }
		}
		else Up = std::min(1.0f, Up + dt * 6.0f);
		if (const Item* raised = player.Raised()) { Shield = raised; Raised = std::min(1.0f, Raised + dt * 9.0f); }
		else Raised = std::max(0.0f, Raised - dt * 7.0f);
		const float slow = Held ? glm::clamp(Held->Rest() * 0.66f, 0.15f, 0.60f) : 0.30f;
		Thrust = Held && Held->Reach() > 5.0f ? 1.0f : 0.0f;
		Swing = std::min(1.0f, Swing + dt / slow);
		Push = std::min(1.0f, Push + dt / 0.22f);
		if (strikes && Swing >= 1.0f) Swing = 0.0f;
		if (uses) Push = 0.0f;
		const vec3& velocity = player.GetBody().Velocity;
		const float pace = player.GetBody().OnGround() ? glm::length(vec2(velocity.x, velocity.z)) : 0.0f, soft = 1.0f - std::exp(-8.0f * dt);
		Walk = std::fmod(Walk + pace * dt * 1.5f, 6.2831853f);
		Sway += (std::min(1.0f, pace / 5.0f) - Sway) * soft;
		Fall += (glm::clamp(velocity.y * 0.0035f, -0.04f, 0.03f) - Fall) * soft;
	}

	HandView::HandView(TileSet& tiles) : m_Skin(tiles.Index("peau")) {}

	void HandView::Build(const World& world, const Player& player, const HandMotion& motion, const ItemModels& models, std::vector<BodyPart>& out) const
	{
		// All in the space of the view: x right, y up, z towards the eye. Kept nearer than any wall can be.
		const vec3 ahead = player.Forward(), right(std::cos(player.Yaw), 0.0f, -std::sin(player.Yaw));
		const glm::mat3 view(right, glm::cross(right, ahead), -ahead);
		const std::uint8_t light = world.GetLight(BlockAt(player.Eye()));
		const float sky = float(light >> 4) / 15.0f, lamp = float(light & 15) / 15.0f;

		const float swing = std::sin(motion.Swing * 3.14159f), wind = std::sin(motion.Swing * 6.2831853f), push = std::sin(motion.Push * 3.14159f), drawn = player.Drawn(), thrust = motion.Thrust;
		// Where the fist is.
		vec3 fist(0.195f, -0.150f, -0.270f);
		fist += vec3(std::sin(motion.Walk) * 0.007f, -std::abs(std::cos(motion.Walk)) * 0.007f, 0.0f) * motion.Sway;
		fist += glm::mix(vec3(-0.085f * swing, 0.040f * wind + 0.02f * swing, -0.030f * swing), vec3(-0.060f * swing, 0.035f * swing, -0.110f * swing), thrust) + vec3(-0.02f, 0.015f, -0.03f) * push;
		fist += vec3(-0.060f, 0.045f + (drawn >= 1.0f ? 0.0015f * std::sin(motion.Walk + motion.Sway + player.Yaw * 90.0f) : 0.0f), 0.02f) * drawn;
		fist.y -= 0.22f * (1.0f - motion.Up) * (1.0f - motion.Up) + motion.Fall;
		const glm::mat3 lean = Turned((thrust > 0.0f ? 0.10f : 0.45f) * swing, kY) * Turned(-(thrust > 0.0f ? 0.12f : 0.95f) * swing - 0.25f * push, kX);

		const auto limb = [&](const vec3& center, const vec3& half, const glm::mat3& turn, const vec3& color)
		{
			BodyPart part;
			part.Center = player.Eye() + view * center;
			part.Half = half;
			part.Turn = view * turn;
			part.Color = color;
			part.Tile = m_Skin;
			part.Sky = sky;
			part.Lamp = lamp;
			out.push_back(part);
		};
		// The middle of an item, from the point of it that is in the fist.
		const auto place = [&](const Item& item, const vec3& at, const glm::mat3& turn, float size, const vec3& grip)
		{
			models.Place(item, player.Eye() + view * (at - turn * (grip * size)), view * turn, size, sky, lamp, out);
		};
		// An arm goes from its fist to the lower corner of the view.
		const auto arm = [&](const vec3& at, float side, bool empty)
		{
			const glm::mat3 turn = lean * Turned(0.50f * side, kY) * Turned(0.62f, kX);
			const float wide = empty ? 1.25f : 1.0f;
			limb(at, vec3(0.019f, 0.021f, 0.023f) * wide, turn, Figure::kSkin);
			limb(at + turn * vec3(0.0f, 0.0f, 0.036f * wide), vec3(0.0235f, 0.0255f, 0.014f) * wide, turn, Figure::kCuff);
			limb(at + turn * vec3(0.0f, 0.0f, 0.100f * wide), vec3(0.022f, 0.024f, 0.052f) * wide, turn, Figure::SleeveOf(player));
		};

		if (motion.Load)
		{
			const vec3 step(std::sin(motion.Walk) * 0.004f * motion.Sway, -std::abs(std::cos(motion.Walk)) * 0.006f * motion.Sway - motion.Fall, 0.0f);
			place(*motion.Load, vec3(0.0f, -0.165f, -0.285f) + step, Turned(0.12f, kX), 0.185f, vec3(0.0f));
			for (const float side : { -1.0f, 1.0f }) arm(vec3(0.112f * side, -0.185f, -0.255f) + step, side, false);
			return;
		}
		const bool shieldOnly = motion.Shield && motion.Raised > 0.0f && motion.Held == motion.Shield;
		if (motion.Shield && motion.Raised > 0.0f)
			place(*motion.Shield, { -0.090f, -0.085f - 0.24f * (1.0f - motion.Raised) * (1.0f - motion.Raised), -0.260f }, Turned(0.30f, kY) * Turned(-0.12f, kX), 0.20f, vec3(0.0f));
		if (shieldOnly) return;   // it is that one, no other
		if (!motion.Held) { arm(fist + vec3(-0.005f, 0.030f, 0.0f), 1.0f, true); return; }

		const bool shoots = models.Of(*motion.Held).Is == ItemModel::Kind::Bow;
		const vec3 bow = shoots ? vec3(-0.035f, 0.030f, -0.085f) : vec3(0.0f);   // at arm's length: its string comes back this way
		arm(fist + bow, 1.0f, false);
		switch (models.Of(*motion.Held).Is)
		{
		case ItemModel::Kind::Block:   // on the fist, a corner ahead
			place(*motion.Held, fist, lean * Turned(0.22f, kX) * Turned(0.78f, kY), 0.088f, { 0.0f, -0.66f, 0.0f });
			break;
		case ItemModel::Kind::Tool:    // by the foot of its handle, the head up and ahead
			place(*motion.Held, fist, lean * Turned(2.38f, kY) * Turned(0.16f, kZ), 0.250f, { -0.27f, -0.27f, 0.0f });
			break;
		case ItemModel::Kind::Bow:     // by the middle of its wood, upright, the string towards who draws it
		{
			const glm::mat3 upright = glm::mat3(-kZ, kY, kX) * glm::transpose(ItemModel::BowAxes());
			place(*motion.Held, fist + bow, lean * Turned(0.75f - 0.45f * drawn, kY) * Turned(-0.22f, kZ) * upright, 0.200f, { -0.21f, 0.21f, 0.0f });
			break;
		}
		case ItemModel::Kind::Flat:    // shown to who holds it
			place(*motion.Held, fist, lean * Turned(0.42f, kY) * Turned(-0.12f, kX), 0.120f, { 0.0f, -0.46f, 0.0f });
			break;
		}
	}
}
