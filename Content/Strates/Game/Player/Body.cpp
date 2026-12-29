#include "Body.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace { constexpr float kSkin = 0.001f; }

	template <class Fn>
	void Body::Meet(const World& world, const glm::vec3& position, bool all, Fn&& fn) const
	{
		const glm::vec3 half(Width * 0.5f, 0.0f, Width * 0.5f);
		const glm::vec3 low = position - half + kSkin, high = position + half + glm::vec3(0.0f, Height, 0.0f) - kSkin;
		const auto within = [](const CellBox& box, const glm::vec3& from, const glm::vec3& to) { return glm::all(glm::lessThan(from, box.High)) && glm::all(glm::greaterThan(to, box.Low)); };
		const glm::ivec3 first = BlockAt(low), last = BlockAt(high);
		for (int y = first.y - 1; y <= last.y; ++y)   // from one lower: some are taller than their cell
			for (int z = first.z; z <= last.z; ++z)
				for (int x = first.x; x <= last.x; ++x)
				{
					const glm::ivec3 cell(x, y, z);
					const BlockTraits& there = world.TraitsAt(cell);
					if (!there.Solid || (y < first.y && !there.Tall)) continue;
					if (!there.Shaped && !there.Layered) { fn(CellBox{ glm::vec3(cell), glm::vec3(cell + 1) }); continue; }
					for (CellBox box : world.BoxesAt(cell))
					{
						if (there.Tall && box.High.y > 0.8f) box.High.y = 1.5f;
						box.Low += glm::vec3(cell);
						box.High += glm::vec3(cell);
						if (within(box, low, high) && (all || !there.Shaped || !within(box, Position - half + kSkin, Position + half + glm::vec3(0.0f, Height, 0.0f) - kSkin))) fn(box);
					}
				}
	}

	bool Body::Overlaps(const World& world, const glm::vec3& position) const
	{
		bool found = false;
		Meet(world, position, true, [&](const CellBox&) { found = true; });
		return found;
	}

	bool Body::Free(const World& world, const glm::vec3& position) const
	{
		bool found = false;
		Meet(world, position, false, [&](const CellBox&) { found = true; });
		return !found;
	}

	bool Body::Holds(const World& world, const glm::vec3& position) const { return Overlaps(world, position - glm::vec3(0.0f, 0.55f, 0.0f)); }

	void Body::Slide(const World& world, int axis, float distance)
	{
		// Short steps: a fast fall does not jump over a floor, nor a run through a pane.
		while (distance != 0.0f)
		{
			const float step = glm::clamp(distance, -0.4f, 0.4f);
			distance -= step;
			glm::vec3 next = Position;
			next[axis] += step;
			const bool down = axis == 1 && step < 0.0f;
			if (down && !Free(world, next - glm::vec3(0.0f, 2.0f * kSkin, 0.0f))) next.y -= 2.0f * kSkin;   // a very short frame falls by less than the skin: that is standing too
			if (axis != 1 && Careful && m_OnGround && Free(world, next) && !Holds(world, next) && Holds(world, Position))
			{
				Velocity[axis] = 0.0f;
				return;
			}
			if (Free(world, next)) { Position = next; continue; }
			// Low steps are walked up.
			if (axis != 1 && m_OnGround)
			{
				bool up = false;
				for (const float rise : { 0.25f, 0.5f })
				{
					const glm::vec3 lift(0.0f, rise + kSkin, 0.0f);
					if (!Free(world, Position + lift) || !Free(world, next + lift)) continue;
					Position = next + lift;
					m_Climbed += rise;
					up = true;
					break;
				}
				if (up) continue;
			}

			// Against the first thing it ran into.
			const float ahead = axis == 1 ? (step > 0.0f ? Height : 0.0f) : (step > 0.0f ? Width * 0.5f : -Width * 0.5f);
			float wall = step > 0.0f ? 1e9f : -1e9f;
			Meet(world, next, false, [&](const CellBox& box) { wall = step > 0.0f ? std::min(wall, box.Low[axis]) : std::max(wall, box.High[axis]); });
			glm::vec3 flush = Position;
			flush[axis] = wall - ahead;
			if (std::abs(flush[axis] - Position[axis]) <= std::abs(step) + (down ? 3.0f : 1.0f) * kSkin && Free(world, flush)) Position = flush;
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
		m_InHot = m_InFluid && world.TraitsAt(cell).Hot;
	}
}
