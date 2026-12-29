#include "NearMap.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	namespace { const glm::ivec2 kAround[4] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }; }

	void NearMap::Forget()
	{
		std::fill(m_Above.begin(), m_Above.end(), Cell{});
		std::fill(m_Cave.begin(), m_Cave.end(), Cell{});
		std::fill(m_Coming.begin(), m_Coming.end(), Cell{});
		m_ToWalk.clear();
		m_Under = false;
		m_Changing = 0;
	}

	glm::vec3 NearMap::LookOf(const World& world, const glm::ivec3& at)
	{
		const BlockTraits& there = world.TraitsAt(at);
		const std::uint16_t tile = there.Tiles[std::size_t(Face::Up)];
		if (tile >= m_Means.size()) m_Means.resize(m_Tiles.Count(), glm::vec3(-1.0f));
		if (tile >= m_Means.size()) return glm::vec3(0.0f);
		glm::vec3& mean = m_Means[tile];
		if (mean.x < 0.0f)
		{
			glm::vec3 sum(0.0f);
			float count = 0.0f;
			for (const Pixel& pixel : m_Tiles.Pixels(tile))
				if (there.Fluid || pixel.A > 110) { sum += glm::pow(glm::vec3(pixel.R, pixel.G, pixel.B) / 255.0f, glm::vec3(2.2f)); count += 1.0f; }
			mean = count > 0.0f ? sum / count : glm::vec3(0.0f);
		}
		return there.Tinted ? mean * world.PlantsAt(at.x, at.z) : mean;
	}

	NearMap::Cell NearMap::FromAbove(const World& world, int x, int z)
	{
		Cell cell{ x, z };
		if (!world.IsLoaded({ x, 0, z })) return cell;
		const float roof = world.RoofOver(x, z);
		if (roof <= 0.0f) return cell;                // nothing there: the void between the islands
		cell.Top = int(std::ceil(roof)) - 1;
		cell.Color = LookOf(world, { x, cell.Top, z });
		if (const BlockTraits& there = world.TraitsAt({ x, cell.Top, z }); there.Fluid && !there.Hot)
		{
			int deep = 1;
			while (deep < 10 && world.TraitsAt({ x, cell.Top - deep, z }).Fluid) ++deep;
			cell.Color *= 1.0f - 0.06f * float(deep);   // the deeper the darker
		}
		return cell;
	}

	void NearMap::Explore(const World& world, const glm::ivec3& feet, bool closed)
	{
		const auto open = [&](int x, int y, int z) { const BlockTraits& there = world.TraitsAt({ x, y, z }); return !there.Solid || there.Layered; };
		// From an open cell down to the ground, or to what is liquid.
		const auto land = [&](int x, int y, int z)
		{
			for (int i = 0; i < 12 && y > 0; ++i, --y)
				if (!open(x, y - 1, z) || world.TraitsAt({ x, y - 1, z }).Fluid) return y;
			return kNowhere;
		};
		const auto keep = [&](int x, int z, int top, const glm::vec3& color) { m_Coming[IndexOf(x, z)] = { x, z, top, color }; };
		if (m_ToWalk.empty())
		{
			std::swap(m_Cave, m_Coming);              // what was found is shown, and the walk starts again
			for (int z = m_From.z - MapPicture::kSide / 2; z <= m_From.z + MapPicture::kSide / 2; ++z)
				for (int x = m_From.x - MapPicture::kSide / 2; x <= m_From.x + MapPicture::kSide / 2; ++x) Shade(x, z);
			std::fill(m_Coming.begin(), m_Coming.end(), Cell{});
			m_From = feet;
			const int ground = open(feet.x, feet.y, feet.z) ? land(feet.x, feet.y, feet.z) : feet.y + 1;
			const int from = ground == kNowhere ? feet.y : ground;
			keep(feet.x, feet.z, from - 1, LookOf(world, { feet.x, from - 1, feet.z }));
			m_ToWalk.push_back({ feet.x, from, feet.z });
		}
		const int sight = closed ? MapPicture::kSide / 2 : kSight;
		for (int i = 0; i < kPerUpdate && !m_ToWalk.empty(); ++i)
		{
			const glm::ivec3 at = m_ToWalk.front();
			m_ToWalk.pop_front();
			for (const glm::ivec2& way : kAround)
			{
				const int x = at.x + way.x, z = at.z + way.y;
				const int dx = x - m_From.x, dz = z - m_From.z;
				if (dx * dx + dz * dz > sight * sight) continue;
				if (const Cell& known = m_Coming[IndexOf(x, z)]; known.X == x && known.Z == z) continue;
				int y = at.y;
				if (!open(x, y, z)) ++y;                                     // a step up
				if (!open(x, y, z) || (y > at.y && !open(at.x, y + 1, at.z)))
				{
					keep(x, z, at.y + 1, LookOf(world, { x, at.y, z }) * 0.30f);   // a wall
					continue;
				}
				const int ground = land(x, y, z);
				if (ground == kNowhere) { keep(x, z, y - 12, glm::vec3(0.004f)); continue; }   // a chasm
				keep(x, z, ground - 1, LookOf(world, { x, ground - 1, z }));
				m_ToWalk.push_back({ x, ground, z });
			}
		}
	}

	void NearMap::Update(const World& world, const glm::vec3& feet, bool closed)
	{
		const glm::ivec3 at(glm::floor(feet));
		// Under the ground: hardly any light of the sky, and a roof. Not for a mere step under a tree.
		const bool under = closed || ((world.GetLight(at + glm::ivec3(0, 1, 0)) >> 4) < 5 && world.RoofOver(at.x, at.z) > feet.y + 3.0f && !world.TraitsAt(at + glm::ivec3(0, 1, 0)).Fluid);
		m_Changing = under == m_Under ? 0 : m_Changing + 1;
		if (m_Changing > 20 || closed != (closed && m_Under))
		{
			m_Under = under;
			m_Changing = 0;
			m_ToWalk.clear();
			std::fill(m_Cave.begin(), m_Cave.end(), Cell{});
			std::fill(m_Coming.begin(), m_Coming.end(), Cell{});
		}
		if (m_Under) { Explore(world, at, closed); return; }

		constexpr int side = MapPicture::kSide, half = side / 2, all = side * side;
		int left = kPerUpdate;
		// First what has just come into sight, then each in turn again: things are built and cut down.
		for (int i = 0; i < all && left > 0; ++i)
		{
			const int x = at.x - half + i % side, z = at.z - half + i / side;
			if (const Cell& cell = m_Above[IndexOf(x, z)]; cell.X == x && cell.Z == z) continue;
			Look(world, x, z);
			--left;
		}
		for (left = std::min(left, kAgain); left > 0; --left, m_Next = (m_Next + 1) % all)
		{
			const int x = at.x - half + m_Next % side, z = at.z - half + m_Next / side;
			Look(world, x, z);
		}
	}

	const NearMap::Cell* NearMap::Find(int x, int z) const
	{
		const Cell& cell = (m_Under ? m_Cave : m_Above)[IndexOf(x, z)];
		return cell.X == x && cell.Z == z && cell.Top != kNowhere ? &cell : nullptr;
	}

	void NearMap::Shade(int x, int z)
	{
		Cell& cell = (m_Under ? m_Cave : m_Above)[IndexOf(x, z)];
		if (cell.X == x && cell.Z == z) cell.Shown = MapPicture::Pack(ColorAt(x, z));
	}

	void NearMap::Look(const World& world, int x, int z)
	{
		Cell& cell = m_Above[IndexOf(x, z)];
		const Cell seen = FromAbove(world, x, z);
		const bool moved = cell.X != seen.X || cell.Z != seen.Z || cell.Top != seen.Top;
		if (!moved && cell.Color == seen.Color) return;
		cell = seen;
		Shade(x, z);
		if (moved) { Shade(x + 1, z); Shade(x, z + 1); }   // it shades those
	}

	glm::vec3 NearMap::ColorAt(int x, int z) const
	{
		const Cell* cell = Find(x, z);
		if (!cell) return glm::vec3(0.0f);
		// The light comes from the north-west: steps show as lines.
		const Cell *north = Find(x, z - 1), *west = Find(x - 1, z);
		const int climbs = (north ? std::clamp(cell->Top - north->Top, -2, 2) : 0) + (west ? std::clamp(cell->Top - west->Top, -2, 2) : 0);
		return cell->Color * 0.85f * (1.0f + (climbs > 0 ? 0.12f : 0.17f) * float(climbs));
	}

	void NearMap::Draw(const glm::vec3& feet, float yaw, MapPicture& out) const
	{
		constexpr int side = MapPicture::kSide;
		const glm::ivec2 corner = glm::ivec2(glm::floor(glm::vec2(feet.x, feet.z))) - side / 2;
		out.Middle = glm::vec2(feet.x, feet.z) - glm::vec2(corner);
		out.Yaw = yaw;
		out.Cells.resize(std::size_t(side * side));
		for (int z = 0; z < side; ++z)
			for (int x = 0; x < side; ++x)
			{
				const Cell* cell = Find(corner.x + x, corner.y + z);
				out.Cells[std::size_t(z * side + x)] = cell ? cell->Shown : 0u;
			}
	}
}
