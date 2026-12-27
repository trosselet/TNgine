#include "Body.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace { constexpr float kSkin = 0.001f; }

	bool Body::Overlaps(const World& world, const glm::vec3& position) const
	{
		const glm::vec3 half(Width * 0.5f, 0.0f, Width * 0.5f);
		const glm::ivec3 low = BlockAt(position - half + kSkin), high = BlockAt(position + half + glm::vec3(0.0f, Height, 0.0f) - kSkin);
		for (int y = low.y; y <= high.y; ++y)
			for (int z = low.z; z <= high.z; ++z)
				for (int x = low.x; x <= high.x; ++x)
					if (const BlockTraits& there = world.TraitsAt({ x, y, z }); there.Solid && (!there.Layered || float(y) + world.TopOf({ x, y, z }) > position.y + kSkin)) return true;
		return false;
	}

	void Body::Slide(const World& world, int axis, float distance)
	{
		// Short steps: a fast fall does not jump over a floor.
		while (distance != 0.0f)
		{
			const float step = glm::clamp(distance, -0.4f, 0.4f);
			distance -= step;
			glm::vec3 next = Position;
			next[axis] += step;
			if (!Overlaps(world, next)) { Position = next; continue; }
			// Low steps are walked up.
			if (axis != 1 && m_OnGround)
			{
				bool up = false;
				for (const float rise : { 0.25f, 0.5f })
				{
					const glm::vec3 lift(0.0f, rise + kSkin, 0.0f);
					if (Overlaps(world, Position + lift) || Overlaps(world, next + lift)) continue;
					Position = next + lift;
					m_Climbed += rise;
					up = true;
					break;
				}
				if (up) continue;
			}

			// Against the wall: the edge of the cell it ran into.
			const float ahead = axis == 1 ? (step > 0.0f ? Height : 0.0f) : (step > 0.0f ? Width * 0.5f : -Width * 0.5f);
			float wall = step > 0.0f ? std::floor(next[axis] + ahead - kSkin) : std::floor(next[axis] + ahead + kSkin) + 1.0f;
			if (axis == 1 && step < 0.0f)   // onto the highest thing under it
			{
				float top = 0.0f;
				const int y = int(std::floor(next.y + kSkin));
				for (int z = int(std::floor(next.z - Width * 0.5f + kSkin)); z <= int(std::floor(next.z + Width * 0.5f - kSkin)); ++z)
					for (int x = int(std::floor(next.x - Width * 0.5f + kSkin)); x <= int(std::floor(next.x + Width * 0.5f - kSkin)); ++x) top = std::max(top, world.TopOf({ x, y, z }));
				wall = float(y) + top;
			}
			glm::vec3 flush = Position;
			flush[axis] = wall - ahead;
			if (std::abs(flush[axis] - Position[axis]) <= std::abs(step) + kSkin && !Overlaps(world, flush)) Position = flush;
			if (axis == 1 && step < 0.0f) m_OnGround = true;
			Velocity[axis] = 0.0f;
			return;
		}
	}

	void Body::Carry(const World& world, const glm::vec3& motion)
	{
		const glm::vec3 own = Velocity;   // a wall stops the ride, not its own steps
		Slide(world, 0, motion.x);
		Slide(world, 2, motion.z);
		Velocity = own;
	}

	void Body::Move(const World& world, float dt)
	{
		m_OnGround = false;
		const glm::vec3 motion = Velocity * dt;
		Slide(world, 1, motion.y);
		Slide(world, 0, motion.x);
		Slide(world, 2, motion.z);
		// To the waist: in thin water one stays on foot.
		const glm::vec3 waist = Position + glm::vec3(0.0f, Height * 0.45f, 0.0f);
		const glm::ivec3 cell = BlockAt(waist);
		m_InFluid = world.TraitsAt(cell).Fluid && (world.TraitsAt(cell + glm::ivec3(0, 1, 0)).Fluid || world.GetMeta(cell) == 0 || waist.y - float(cell.y) < FluidBlock::Level(world.GetMeta(cell)));
	}
}
