#include "Figure.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Items/Mantle.h>
#include <Game/Render/ItemModel.h>
#include <Game/Session/HandView.h>
#include <Game/World/World.h>

#include "Player.h"

namespace Strates
{
	using glm::vec3, glm::mat4;

	namespace
	{
		const vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);
		constexpr float kHip = 0.75f, kShoulder = 1.38f;

		const ArmourSet* Worn(const Player& player, Armour::Part part)
		{
			const auto* piece = dynamic_cast<const Armour*>(player.Suit[std::size_t(part)].What);
			return piece ? &piece->Of() : nullptr;
		}
		mat4 Moved(const mat4& frame, const vec3& by) { return glm::translate(frame, by); }
		mat4 Turned(const mat4& frame, float angle, const vec3& axis) { return glm::rotate(frame, angle, axis); }
	}

	vec3 Figure::SleeveOf(const Player& player)
	{
		const auto* coat = dynamic_cast<const Mantle*>(player.Worn.What);
		return coat ? coat->Color() : kTunic;
	}

	void Figure::Update(const Player& player, float dt)
	{
		if (!m_Known) { m_Yaw = player.Yaw; m_Known = true; }
		// On the move the body goes the way of the look; still, only when the head has turned too far.
		const vec3& velocity = player.GetBody().Velocity;
		float off = std::remainder(player.Yaw - m_Yaw, 6.2831853f);
		if (glm::length(glm::vec2(velocity.x, velocity.z)) > 0.4f || player.Riding() || player.Seated) m_Yaw += off * std::min(1.0f, dt * 9.0f);
		else if (std::abs(off) > 0.8f) m_Yaw += off - std::copysign(0.8f, off);
		const bool swims = player.GetBody().InFluid() && !player.GetBody().OnGround() && !player.Riding() && !player.Seated && glm::length(velocity) > 1.0f;
		const float wanted = player.Soaring() ? 1.0f : swims ? 0.85f : 0.0f;
		m_Stretched += (wanted - m_Stretched) * std::min(1.0f, dt * 6.0f);
	}

	void Figure::Build(const World& world, const Player& player, const HandMotion& motion, const ItemModels& models, float time, std::vector<BodyPart>& out) const
	{
		const Body& body = player.GetBody();
		const std::uint8_t light = world.GetLight(BlockAt(player.Eye()));
		const float sky = float(light >> 4) / 15.0f, lamp = float(light & 15) / 15.0f;

		// In frames that each go with a limb: x to its right, y up, z ahead is -1.
		const auto box = [&](const mat4& frame, const vec3& center, const vec3& half, const vec3& color, std::uint16_t tile, float glow = 0.0f)
		{
			BodyPart part;
			part.Center = vec3(frame * glm::vec4(center, 1.0f));
			part.Half = half;
			part.Turn = glm::mat3(frame);
			part.Color = color;
			part.Tile = tile;
			part.Glow = glow;
			part.Sky = sky;
			part.Lamp = lamp;
			out.push_back(part);
		};

		const bool sits = player.Seated || player.Riding();
		const float low = player.Crouching(), lift = player.Eye().y + Player::kCrouch * low - Player::kEyeHeight - body.Position.y;   // the saddle, the seat, a step just climbed
		mat4 root = Turned(Moved(mat4(1.0f), body.Position + vec3(0.0f, lift, 0.0f)), m_Yaw, kY);
		if (m_Stretched > 0.01f)   // lies along its way
			root = Moved(Turned(Moved(root, { 0.0f, 0.9f, 0.0f }), m_Stretched * (-1.35f + player.Pitch), kX), { 0.0f, -0.9f, 0.0f });
		else if (player.Seated && !player.Riding()) root = Moved(root, { 0.0f, 0.1f, 0.0f });

		const float stride = std::sin(motion.Walk * 1.0f) * 0.75f * motion.Sway, breath = std::sin(time * 1.7f) * 0.006f;
		const bool aloft = !body.OnGround() && !sits && m_Stretched < 0.5f && !body.InFluid();
		const ArmourSet *helm = Worn(player, Armour::Part::Head), *greaves = Worn(player, Armour::Part::Legs), *boots = Worn(player, Armour::Part::Feet);
		const auto* coat = dynamic_cast<const Mantle*>(player.Worn.What);
		const vec3 sleeve = SleeveOf(player), hair(0.42f, 0.24f, 0.20f);

		// ---- Legs ----
		for (int side = -1; side <= 1; side += 2)
		{
			const float s = float(side);
			mat4 leg = Moved(low > 0.01f ? glm::scale(root, vec3(1.0f, 1.0f - 0.24f * low, 1.0f)) : root, { 0.115f * s, kHip, 0.0f });
			if (sits) leg = Turned(Turned(leg, 1.35f, kX), -0.22f * s, kZ);
			else if (m_Stretched > 0.3f) leg = Turned(leg, std::sin(time * 7.0f + s * 1.57f) * 0.18f * (body.InFluid() ? 1.6f : 0.4f), kX);
			else if (player.Carried) leg = Turned(leg, -0.30f + 0.08f * s + 0.06f * std::sin(time * 2.3f), kX);
			else leg = Turned(leg, aloft ? 0.30f * s : stride * s, kX);
			box(leg, { 0.0f, -0.29f, 0.0f }, { 0.105f, 0.29f, 0.11f }, kTrousers, m_Cloth);
			if (greaves) box(leg, { 0.0f, -0.25f, 0.0f }, { 0.122f, 0.235f, 0.127f }, greaves->Color, m_Cloth);
			if (greaves) box(leg, { 0.0f, -0.36f, -0.125f }, { 0.075f, 0.06f, 0.02f }, greaves->Edge, m_Cloth);
			box(leg, { 0.0f, -0.655f, -0.02f }, { 0.118f, 0.095f, 0.145f }, boots ? boots->Color : vec3(0.42f, 0.27f, 0.22f), m_Cloth);
			if (boots) box(leg, { 0.0f, -0.575f, -0.01f }, { 0.127f, 0.025f, 0.135f }, boots->Edge, m_Cloth);
		}

		if (low > 0.01f) root = Moved(Turned(Moved(root, { 0.0f, kHip * (1.0f - 0.24f * low), 0.06f * low }), -0.42f * low, kX), { 0.0f, -kHip, 0.0f });   // bent over the knees

		// ---- Trunk ----
		box(root, { 0.0f, kHip + 0.32f + breath, 0.0f }, { 0.225f, 0.33f, 0.125f }, kTunic, m_Cloth);
		box(root, { 0.0f, kHip + 0.06f, 0.0f }, { 0.232f, 0.035f, 0.132f }, vec3(0.42f, 0.27f, 0.22f), m_Cloth);          // a belt
		box(root, { 0.0f, kHip + 0.06f, -0.135f }, { 0.04f, 0.03f, 0.01f }, vec3(0.95f, 0.78f, 0.42f), m_Cloth, 0.1f);
		box(root, { 0.0f, kShoulder + 0.005f + breath, 0.0f }, { 0.15f, 0.045f, 0.135f }, vec3(0.93f, 0.48f, 0.38f), m_Cloth);   // a scarf, and its end down the back
		if (!coat && !player.Sails() && !player.Packs()) box(Turned(Moved(root, { 0.08f, kShoulder, 0.13f }), -0.10f - 0.35f * motion.Sway, kX), { 0.0f, -0.17f, 0.012f }, { 0.055f, 0.18f, 0.012f }, vec3(0.93f, 0.48f, 0.38f), m_Cloth);
		if (coat)
		{
			box(root, { 0.0f, kHip + 0.33f + breath, 0.0f }, { 0.245f, 0.335f, 0.145f }, coat->Color(), m_Cloth);
			const mat4 tail = Turned(Moved(root, { 0.0f, kShoulder - 0.03f, 0.15f }), -0.06f - 0.45f * motion.Sway - (aloft ? 0.5f : 0.0f), kX);
			box(tail, { 0.0f, -0.42f, 0.012f }, { 0.215f, 0.43f, 0.014f }, coat->Color() * 0.82f, m_Cloth);
		}
		const Backpack* pack = player.Packs();
		if (pack)
		{
			const bool large = pack->More() > Inventory::kBelt;
			const float high = large ? 0.25f : 0.18f;
			const vec3 strap(0.42f, 0.27f, 0.22f), at(0.0f, kShoulder - 0.05f - high + breath, 0.235f);
			box(root, at, { large ? 0.19f : 0.15f, high, 0.085f }, pack->Color(), m_Cloth);
			box(root, at + vec3(0.0f, high - 0.05f, 0.012f), { large ? 0.20f : 0.16f, 0.065f, 0.092f }, pack->Color() * 0.80f, m_Cloth);
			box(root, at + vec3(0.0f, high - 0.13f, 0.095f), { 0.025f, 0.035f, 0.015f }, vec3(0.95f, 0.78f, 0.42f), m_Cloth, 0.1f);
			if (large) box(root, at + vec3(0.0f, high + 0.05f, 0.0f), { 0.22f, 0.055f, 0.06f }, vec3(0.86f, 0.76f, 0.60f), m_Cloth);   // a roll on it
			for (int side = -1; side <= 1; side += 2) box(root, { 0.13f * float(side), kHip + 0.42f + breath, -0.135f }, { 0.025f, 0.21f, 0.012f }, strap, m_Cloth);
		}
		if (const auto* sails = player.Sails(); sails && !player.Soaring())   // folded on its back
			for (int side = -1; side <= 1; side += 2)
				box(Turned(Moved(root, { 0.10f * float(side), kShoulder - 0.30f, pack ? 0.35f : 0.20f }), 0.10f * float(side), kZ), vec3(0.0f), { 0.075f, 0.36f, 0.018f }, sails->Color(), m_Cloth);

		// ---- Head ----
		const float turnedBy = std::clamp(std::remainder(player.Yaw - m_Yaw, 6.2831853f), -1.0f, 1.0f);
		mat4 head = Turned(Moved(root, { 0.0f, kShoulder + 0.04f + breath, 0.0f }), turnedBy, kY);
		head = Turned(head, m_Stretched > 0.3f ? 0.9f * m_Stretched : player.Pitch * 0.85f, kX);
		box(head, { 0.0f, 0.22f, 0.0f }, { 0.205f, 0.205f, 0.200f }, kSkin, m_Skin);
		for (int side = -1; side <= 1; side += 2)
		{
			box(head, { 0.085f * float(side), 0.215f, -0.200f }, { 0.040f, 0.045f, 0.004f }, vec3(0.98f), m_Skin, 0.15f);
			box(head, { 0.075f * float(side), 0.210f, -0.203f }, { 0.024f, 0.036f, 0.004f }, vec3(0.16f, 0.20f, 0.30f), m_Skin);
		}
		if (helm)
		{
			box(head, { 0.0f, 0.375f, 0.0f }, { 0.228f, 0.085f, 0.222f }, helm->Color, m_Cloth);
			box(head, { 0.0f, 0.230f, 0.115f }, { 0.228f, 0.130f, 0.110f }, helm->Color, m_Cloth);
			box(head, { 0.0f, 0.300f, 0.0f }, { 0.234f, 0.022f, 0.228f }, helm->Edge, m_Cloth);
		}
		else
		{
			box(head, { 0.0f, 0.400f, 0.005f }, { 0.218f, 0.050f, 0.215f }, hair, m_Cloth);
			box(head, { 0.0f, 0.270f, 0.125f }, { 0.218f, 0.140f, 0.092f }, hair, m_Cloth);
			box(head, { 0.05f, 0.345f, -0.205f }, { 0.150f, 0.030f, 0.012f }, hair, m_Cloth);
		}

		// ---- Arms ----
		const float swing = std::sin(motion.Swing * 3.14159f), push = std::sin(motion.Push * 3.14159f);
		for (int side = -1; side <= 1; side += 2)
		{
			const float s = float(side);
			const bool right = side > 0;
			mat4 arm = Moved(root, { 0.295f * s, kShoulder - 0.06f + breath, 0.0f });
			float reach = sits ? 0.7f : -stride * s * 0.9f;
			if (m_Stretched > 0.3f) reach = body.InFluid() ? 2.6f + 0.5f * std::sin(time * 5.0f + s * 1.57f) : 2.5f;
			else if (player.Carried) reach = 3.05f;   // hung by the hands
			else if (aloft) reach = 0.35f;
			if (motion.Load) reach = 1.15f;
			else if (right)
			{
				if (motion.Held) reach = reach * 0.45f + 0.75f * motion.Up;   // held out, for all to see
				if (motion.Held) arm = Turned(arm, -0.42f * motion.Up * (1.0f - player.Drawn()), kY);
				reach = glm::mix(reach, 1.45f + player.Pitch, player.Drawn());
				arm = Turned(arm, -0.35f * swing, kY);
				reach += (motion.Thrust > 0.0f ? 1.0f : 1.5f) * swing + 0.6f * push;
			}
			else
			{
				reach = glm::mix(reach, 1.45f + player.Pitch, std::max(motion.Raised, player.Drawn()));
				if (motion.Raised > 0.0f) arm = Turned(arm, -0.5f * motion.Raised, kY);
			}
			arm = Turned(Turned(arm, reach, kX), (motion.Load ? -0.06f : right && motion.Held ? 0.20f : 0.05f) * s, kZ);
			box(arm, { 0.0f, -0.16f, 0.0f }, { 0.080f, 0.21f, 0.085f }, sleeve, m_Cloth);
			box(arm, { 0.0f, -0.385f, 0.0f }, { 0.086f, 0.022f, 0.091f }, kCuff, m_Cloth);
			box(arm, { 0.0f, -0.475f, 0.0f }, { 0.068f, 0.072f, 0.074f }, kSkin, m_Skin);

			const mat4 palm = Moved(arm, { 0.0f, -0.49f, 0.0f });
			if (motion.Load)
			{
				if (right) models.Place(*motion.Load, vec3(Moved(root, { 0.0f, kShoulder - 0.22f + breath, -0.52f }) * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)), glm::mat3(root), 0.56f, sky, lamp, out);
				continue;
			}
			const Item* thing = right ? motion.Held : motion.Raised > 0.0f ? motion.Shield : nullptr;
			if (!thing || (right && motion.Raised > 0.0f && thing == motion.Shield)) continue;
			const auto place = [&](const mat4& frame, float size, const vec3& grip)
			{
				models.Place(*thing, vec3(frame * glm::vec4(-grip * size, 1.0f)), glm::mat3(frame), size, sky, lamp, out);
			};
			if (!right) place(Moved(Turned(palm, 1.57f, kX), { 0.0f, 0.0f, 0.12f }), 0.85f, vec3(0.0f));
			else switch (models.Of(*thing).Is)
			{
			case ItemModel::Kind::Block: place(Turned(Moved(palm, { 0.0f, -0.08f, -0.10f }), 0.78f, kY), 0.30f, vec3(0.0f)); break;
			// The picture stands in the plane of the walk: its right goes ahead.
			case ItemModel::Kind::Tool: place(Turned(Turned(palm, 1.5708f, kY), -0.62f, kZ), 0.92f, { -0.27f, -0.27f, 0.0f }); break;
			// It shoots along the arm, across the hand.
			case ItemModel::Kind::Bow: place(palm * mat4(glm::mat3(-kY, -kZ, kX) * glm::transpose(ItemModel::BowAxes())), 0.80f, { -0.21f, 0.21f, 0.0f }); break;
			case ItemModel::Kind::Flat: place(Turned(Turned(Moved(palm, { 0.0f, -0.04f, -0.08f }), 1.5708f, kY), -0.5f, kZ), 0.40f, { 0.0f, -0.2f, 0.0f }); break;
			}
		}
	}
}
