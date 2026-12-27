#include "RailBlock.h"

#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	RailBlock::RailBlock(std::string id, std::string name, bool pushes) : ShapedBlock(std::move(id), std::move(name)), m_Pushes(pushes)
	{
		m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	bool RailBlock::IsRail(const World& world, const ivec3& at) { return dynamic_cast<const RailBlock*>(&world.BlockAt(at)) != nullptr; }

	std::optional<ivec3> RailBlock::Next(const World& world, const ivec3& at, int side)
	{
		const ivec3 beside = at + WayOf(std::uint8_t(side)), up(0, 1, 0);
		if (IsRail(world, beside)) return beside;
		if (IsRail(world, beside + up) && !world.TraitsAt(at + up).Solid) return beside + up;
		if (IsRail(world, beside - up) && !world.TraitsAt(beside).Solid) return beside - up;
		return {};
	}

	void RailBlock::Join(World& world, const ivec3& at)
	{
		const auto look = [&](const ivec3& rail)
		{
			if (!IsRail(world, rail)) return;
			int meta = 0;
			for (int side = 0; side < 4; ++side)
				if (const auto next = Next(world, rail, side)) meta |= (next->y > rail.y ? 17 : 1) << side;
			if (meta != world.GetMeta(rail)) world.SetBlock(rail, world.GetBlock(rail), std::uint8_t(meta));
		};
		look(at);
		for (int side = 0; side < 4; ++side)
			for (int rise = -1; rise <= 1; ++rise) look(at + WayOf(std::uint8_t(side)) + ivec3(0, rise, 0));
	}

	void RailBlock::OnSet(World& world, const ivec3& at) const { Join(world, at); }

	void RailBlock::OnNeighbourChanged(World& world, const ivec3& at) const
	{
		if (!CanStay(world, at)) world.Break(at);
		else Join(world, at);
	}

	bool RailBlock::CanStay(const World& world, const ivec3& at) const { return world.TopOf(at - ivec3(0, 1, 0)) >= 1.0f; }

	template <class Fn>
	void RailBlock::Lay(std::uint8_t meta, Fn&& fn)
	{
		constexpr float kLow = 0.0625f, kTop = 0.1875f, kBar = 0.125f;
		fn(0, vec3(0.3125f, 0.0f, 0.3125f), vec3(0.6875f, kLow, 0.6875f), true);
		fn(0, vec3(0.5f - kBar, kLow, 0.5f - kBar), vec3(0.5f + kBar, kTop, 0.5f + kBar), false);
		for (int side = 0; side < 4; ++side)
		{
			if (!(meta & (1 << side))) continue;
			if (meta & (16 << side))   // three steps up
				for (int step = 0; step < 3; ++step) fn(side, vec3(0.625f + 0.125f * float(step), kLow, 0.5f - kBar), vec3(0.75f + 0.125f * float(step), 0.375f + 0.3125f * float(step), 0.5f + kBar), false);
			else
			{
				fn(side, vec3(0.625f, kLow, 0.5f - kBar), vec3(1.0f, kTop, 0.5f + kBar), false);
				fn(side, vec3(0.75f, 0.0f, 0.25f), vec3(0.875f, kLow, 0.75f), true);
			}
		}
	}

	void RailBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		Lay(meta, [&](int side, const vec3& low, const vec3& high, bool) { AddTurned(out, std::uint8_t(side), low, high); });
	}

	std::uint16_t RailBlock::BoxTile(int box, int, std::uint8_t meta) const
	{
		int i = 0;
		bool wood = false;
		Lay(meta, [&](int, const vec3&, const vec3&, bool sleeper) { if (i++ == box) wood = sleeper; });
		return m_Traits.Tiles[std::size_t(wood ? Face::Down : Face::Up)];
	}
}
