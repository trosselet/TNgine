#pragma once

#include <string>

#include "TileSet.h"

namespace Strates
{
	// Paints a tile of the game from its name. Every picture of Strates is made here, by code.
	TilePixels PaintTile(const std::string& name, std::uint32_t seed);
}
