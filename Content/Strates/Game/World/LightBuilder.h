#pragma once

#include <array>

#include <Game/Blocks/BlockRegistry.h>

#include "Column.h"

namespace Strates
{
	// A column (index 4) and its eight neighbours, row by row along +X then +Z.
	using ColumnNeighbourhood = std::array<ColumnData, 9>;

	// The light of the middle column: the sun straight down, then both lights spreading from cell to
	// cell. Light travels 15 cells at most, less than a column: the neighbours are enough, and the same
	// blocks always give the same light. Runs on any thread.
	std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> BuildLight(const ColumnNeighbourhood& around, const BlockTraits* traits);
}
