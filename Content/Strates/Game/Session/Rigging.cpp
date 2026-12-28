#include "Rigging.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Player/Player.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

	void Rigging::Build(const World& world, const Player& player, const vec3& hand, std::uint16_t cloth, float time, std::vector<BodyPart>& out)
	{
		const std::uint8_t light = world.GetLight(BlockAt(player.Eye()));
		const auto add = [&](const vec3& at, const vec3& half, const vec3& color, const glm::mat3& turn, float glow)
		{
			BodyPart part;
			part.Center = at;
			part.Half = half;
			part.Color = color;
			part.Turn = turn;
			part.Tile = cloth;
			part.Glow = glow;
			part.Sky = float(light >> 4) / 15.0f;
			part.Lamp = float(light & 15) / 15.0f;
			out.push_back(part);
		};
		if (const auto& hook = player.Hook(); hook.On)
		{
			const vec3 along = hook.At - hand;
			const glm::mat3 turn(glm::inverse(glm::lookAt(vec3(0.0f), along + vec3(1e-4f, 0.0f, 0.0f), vec3(0, 1, 0))));
			add(hand + along * 0.5f, { 0.012f, 0.012f, glm::length(along) * 0.5f }, { 0.96f, 0.86f, 0.70f }, turn, 0.2f);
			add(hook.At, { 0.09f, 0.09f, 0.14f }, { 0.80f, 0.72f, 0.70f }, turn, 0.1f);
		}
		if (player.Soaring() && player.Sails())
		{
			// Over the head, a little ahead: its edge shows at the top of the view.
			const vec3 forward = player.Forward(), right(std::cos(player.Yaw), 0.0f, -std::sin(player.Yaw)), up = glm::cross(right, forward);
			for (int side = -1; side <= 1; side += 2)
				for (int rib = 0; rib < 3; ++rib)
				{
					const float out_ = 0.30f + 0.46f * float(rib), droop = 0.05f * float(rib * rib) - 0.02f * std::sin(time * 9.0f + float(rib));
					const glm::mat3 turn = glm::mat3(right, up, -forward) * glm::mat3(glm::rotate(glm::mat4(1.0f), -0.10f * float(side * (rib + 1)), vec3(0, 0, 1)));
					add(player.Eye() + forward * (0.86f - 0.10f * float(rib)) + right * (out_ * float(side)) + up * (0.60f - droop), { 0.225f, 0.012f, 0.30f - 0.05f * float(rib) }, player.Sails()->Color() * (1.0f - 0.10f * float(rib)), turn, 0.15f);
				}
		}
	}
}
