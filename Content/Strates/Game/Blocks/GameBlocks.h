#pragma once

#include "BlockRegistry.h"

namespace Strates
{
	// Fills the registry with the blocks of the game. A new block is one line there and one tile in
	// Render/TilePainter.cpp.
	void RegisterGameBlocks(BlockRegistry& blocks);
}
