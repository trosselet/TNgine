#include "Debris.h"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Render/TileSet.h>
#include <Game/World/World.h>

namespace Strates
{
	Debris::Look Debris::Of(const TileSet& tiles, std::uint16_t tile, std::uint16_t plain, float size)
	{
		glm::vec3 sum(0.0f);
		int seen = 0, count = 0;
		for (const Pixel& pixel : tiles.Pixels(tile))
		{
			++count;
			if (pixel.A <= 127) continue;
			++seen;
			sum += glm::vec3(pixel.R, pixel.G, pixel.B) / 255.0f;
		}
		if (seen == count || seen == 0) return { tile, glm::vec3(1.0f), 0.0f, size };
		return { plain, sum / float(seen), 0.0f, size };
	}

	void Debris::Burst(const World& world, const glm::vec3& at, const glm::vec3& toward, float spread, int count, const Look& look)
	{
		const std::uint8_t light = world.GetLight(BlockAt(at + (glm::length(toward) > 0.01f ? glm::normalize(toward) * 0.3f : glm::vec3(0.0f))));
		const auto side = [&] { return m_Dice.Unit() * 2.0f - 1.0f; };
		for (int i = 0; i < count && m_Bits.size() < kMost; ++i)
			m_Bits.push_back({ at + glm::vec3(side(), side(), side()) * 0.08f, toward * (0.5f + 0.8f * m_Dice.Unit()) + glm::vec3(side(), side() + 0.4f, side()) * spread, look, 0.0f,
				0.35f + 0.35f * m_Dice.Unit(), m_Dice.Unit() * 6.28f, float(light >> 4) / 15.0f, float(light & 15) / 15.0f });
	}

	void Debris::Update(const World& world, float dt)
	{
		std::erase_if(m_Bits, [&](Bit& bit)
		{
			if ((bit.Age += dt) > bit.Stays) return true;
			bit.Velocity.y -= 16.0f * dt;
			const glm::vec3 next = bit.At + bit.Velocity * dt;
			if (world.TraitsAt(BlockAt(next)).Solid && !world.TraitsAt(BlockAt(bit.At)).Solid) bit.Velocity = glm::vec3(bit.Velocity.x * 0.4f, -bit.Velocity.y * 0.25f, bit.Velocity.z * 0.4f);
			else bit.At = next;
			return false;
		});
	}

	void Debris::Build(std::vector<BodyPart>& out) const
	{
		for (const Bit& bit : m_Bits)
		{
			BodyPart part;
			part.Center = bit.At;
			part.Half = glm::vec3(bit.As.Size * (1.0f - 0.7f * bit.Age / bit.Stays));
			part.Turn = glm::mat3(glm::rotate(glm::mat4(1.0f), bit.Turn + bit.Age * 9.0f, glm::vec3(0.6f, 0.64f, 0.48f)));
			part.Color = bit.As.Color;
			part.Tile = bit.As.Tile;
			part.Glow = bit.As.Glow;
			part.Sky = bit.Sky;
			part.Lamp = bit.Lamp;
			out.push_back(part);
		}
	}
}
