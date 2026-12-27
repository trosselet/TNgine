#include "Volley.h"

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Player/BlockRay.h>
#include <Game/World/World.h>

namespace Strates
{
	void Volley::Throw(const glm::vec3& from, const glm::vec3& velocity, float harm, const glm::vec3& color)
	{
		if (m_Shards.size() < 64) m_Shards.push_back({ from, velocity, from, color, harm, 0.0f });
	}

	void Volley::Update(const World& world, Population& creatures, float dt)
	{
		std::erase_if(m_Shards, [&](Shard& shard)
		{
			if ((shard.Age += dt) > 5.0f) return true;
			shard.Velocity.y -= 11.0f * dt;
			const float speed = glm::length(shard.Velocity), step = speed * dt;
			if (step <= 0.0f) return false;
			const glm::vec3 way = shard.Velocity / speed;
			const BlockHit wall = CastBlockRay(world, shard.At, way, step);
			// Plants do not stop it.
			const bool stopped = wall.Hit && world.TraitsAt(wall.Block).Solid;
			if (Creature* who = creatures.Aimed(shard.At, way, stopped ? wall.Distance : step))
			{
				if (OnHit) OnHit(shard.At, true);
				creatures.Strike(*who, shard.Harm, shard.Origin);
				return true;
			}
			if (stopped)
			{
				if (OnHit) OnHit(shard.At + way * wall.Distance, false);
				return true;
			}
			shard.At += way * step;
			return false;
		});
	}

	void Volley::Build(std::vector<BodyPart>& out) const
	{
		for (const Shard& shard : m_Shards)
		{
			BodyPart part;
			part.Center = shard.At;
			part.Half = { 0.035f, 0.035f, 0.13f };
			const glm::mat4 aim = glm::inverse(glm::lookAt(glm::vec3(0.0f), shard.Velocity + glm::vec3(1e-4f, 0.0f, 0.0f), glm::vec3(0, 1, 0)));
			part.Turn = glm::mat3(glm::rotate(aim, shard.Age * 14.0f, glm::vec3(0, 0, 1)));
			part.Color = shard.Color;
			part.Tile = m_Tile;
			part.Glow = 0.7f;
			out.push_back(part);
		}
	}
}
