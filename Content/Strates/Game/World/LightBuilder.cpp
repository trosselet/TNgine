#include "LightBuilder.h"

#include <algorithm>
#include <cstring>

namespace Strates
{
	namespace
	{
		// The middle column and 16 cells around it.
		constexpr int kMargin = 16;
		constexpr int kSpan = kSectionSize + 2 * kMargin;
		constexpr int kLayer = kSpan * kSpan;
		constexpr int kCells = kLayer * kWorldHeight;
		constexpr int At(int x, int y, int z) { return x + z * kSpan + y * kLayer; }

		struct Workspace
		{
			std::vector<std::uint8_t> Loss = std::vector<std::uint8_t>(kCells);
			std::vector<std::uint8_t> Sky = std::vector<std::uint8_t>(kCells);
			std::vector<std::uint8_t> Glow = std::vector<std::uint8_t>(kCells);
			std::vector<int> Queue, Emitters;
		};

		// Cells next to each other: light goes down to its neighbours, losing one and what they absorb.
		void Spread(std::vector<std::uint8_t>& light, const std::vector<std::uint8_t>& loss, std::vector<int>& queue, int high)
		{
			for (std::size_t head = 0; head < queue.size(); ++head)
			{
				const int cell = queue[head];
				const int level = light[std::size_t(cell)];
				if (level <= 1) continue;
				const int x = cell % kSpan, z = cell / kSpan % kSpan, y = cell / kLayer;
				auto reach = [&](int next)
				{
					const int arrives = level - std::max<int>(1, loss[std::size_t(next)]);
					if (arrives > light[std::size_t(next)])
					{
						light[std::size_t(next)] = std::uint8_t(arrives);
						queue.push_back(next);
					}
				};
				if (x > 0) reach(cell - 1);
				if (x < kSpan - 1) reach(cell + 1);
				if (z > 0) reach(cell - kSpan);
				if (z < kSpan - 1) reach(cell + kSpan);
				if (y > 0) reach(cell - kLayer);
				if (y < high - 1) reach(cell + kLayer);
			}
		}
	}

	std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> BuildLight(const ColumnNeighbourhood& around, const BlockTraits* traits)
	{
		thread_local Workspace work;
		work.Queue.clear();
		work.Emitters.clear();

		// Over the highest section that holds something there is only the sun; one more, for what shines up there.
		int sections = 1;
		for (const ColumnData& column : around) for (int s = 0; s < kSectionsHigh; ++s) if (column.Blocks[std::size_t(s)] != EmptySection()) sections = std::max(sections, s + 1);
		sections = std::min(sections + 1, kSectionsHigh);
		const int high = sections * kSectionSize;
		std::memset(work.Glow.data(), 0, std::size_t(high) * kLayer);

		// ---- What each cell absorbs ----
		for (int cz = 0; cz < 3; ++cz)
			for (int cx = 0; cx < 3; ++cx)
			{
				const ColumnData& column = around[std::size_t(cz * 3 + cx)];
				const int baseX = (cx - 1) * kSectionSize + kMargin, baseZ = (cz - 1) * kSectionSize + kMargin;
				const int x0 = std::max(0, -baseX), x1 = std::min(kSectionSize, kSpan - baseX);
				const int z0 = std::max(0, -baseZ), z1 = std::min(kSectionSize, kSpan - baseZ);
				for (int s = 0; s < sections; ++s)
				{
					const SectionBlocks& blocks = *column.Blocks[std::size_t(s)];
					const bool empty = column.Blocks[std::size_t(s)] == EmptySection();
					for (int y = 0; y < kSectionSize; ++y)
						for (int z = z0; z < z1; ++z)
						{
							std::uint8_t* out = &work.Loss[std::size_t(At(baseX + x0, s * kSectionSize + y, baseZ + z))];
							if (empty) { std::memset(out, 0, std::size_t(x1 - x0)); continue; }
							const BlockId* ids = &blocks.Ids[std::size_t(CellIndex(x0, y, z))];
							for (int x = x0; x < x1; ++x, ++out, ++ids)
							{
								const BlockTraits& t = traits[*ids];
								*out = t.LightLoss;
								if (t.LightEmitted)
								{
									const int cell = At(baseX + x, s * kSectionSize + y, baseZ + z);
									work.Glow[std::size_t(cell)] = t.LightEmitted;
									work.Emitters.push_back(cell);
								}
							}
						}
				}
			}

		// ---- The sun, straight down; `ground` is where each shaft starts to fade ----
		std::array<int, kLayer> ground;
		for (int i = 0; i < kLayer; ++i)
		{
			int level = kMaxLight;
			ground[std::size_t(i)] = 0;
			for (int y = high - 1; y >= 0; --y)
			{
				const std::size_t cell = std::size_t(i + y * kLayer);
				level = std::max(0, level - work.Loss[cell]);
				work.Sky[cell] = std::uint8_t(level);
				if (level < kMaxLight && ground[std::size_t(i)] == 0) ground[std::size_t(i)] = y + 1;
				if (level > 1 && level < kMaxLight) work.Queue.push_back(int(cell));   // under leaves, in water
			}
		}
		// Bright cells beside a shaded one: that is where the light turns the corner.
		for (int z = 0; z < kSpan; ++z)
			for (int x = 0; x < kSpan; ++x)
			{
				const int own = ground[std::size_t(x + z * kSpan)];
				int highest = own;
				if (x > 0) highest = std::max(highest, ground[std::size_t(x - 1 + z * kSpan)]);
				if (x < kSpan - 1) highest = std::max(highest, ground[std::size_t(x + 1 + z * kSpan)]);
				if (z > 0) highest = std::max(highest, ground[std::size_t(x + (z - 1) * kSpan)]);
				if (z < kSpan - 1) highest = std::max(highest, ground[std::size_t(x + (z + 1) * kSpan)]);
				for (int y = own; y <= std::min(highest, high - 1); ++y) work.Queue.push_back(At(x, y, z));
			}
		Spread(work.Sky, work.Loss, work.Queue, high);

		work.Queue = work.Emitters;
		Spread(work.Glow, work.Loss, work.Queue, high);

		// ---- The middle column ----
		std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> result;
		result.fill(UniformLight(true));
		for (int s = 0; s < sections; ++s)
		{
			auto light = std::make_shared<SectionLight>();
			bool bright = true;
			for (int y = 0; y < kSectionSize; ++y)
				for (int z = 0; z < kSectionSize; ++z)
				{
					const std::size_t from = std::size_t(At(kMargin, s * kSectionSize + y, kMargin + z));
					std::uint8_t* out = &(*light)[std::size_t(CellIndex(0, y, z))];
					for (std::size_t x = 0; x < kSectionSize; ++x)
					{
						out[x] = std::uint8_t((work.Sky[from + x] << 4) | work.Glow[from + x]);
						bright &= out[x] == (kMaxLight << 4);
					}
				}
			result[std::size_t(s)] = bright ? UniformLight(true) : std::shared_ptr<const SectionLight>(std::move(light));
		}
		return result;
	}
}
