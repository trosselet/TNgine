#pragma once

#include "BlockRegistry.h"

namespace Strates
{
	// The colours one paints with: plasters "enduit_<key>" and glass "verre_<key>". `Pigment` is the item each comes from.
	struct PaintColor { const char* Key; const char* Name; const char* Pigment; int Rgb; };
	inline constexpr PaintColor kPaintColors[] = {
		{ "blanc", "White", "givrine", 0xF4EFE8 }, { "noir", "Black", "eclat_braisite", 0x35303E }, { "rouge", "Red", "feuillet", 0xC8434A }, { "orange", "Orange", "epi_thermelle", 0xEE8A3C },
		{ "jaune", "Yellow", "ocrelle", 0xF2CB55 }, { "vert", "Green", "lamelles", 0x55A66B }, { "bleu", "Blue", "eclat_verdine", 0x3F78BE }, { "violet", "Purple", "clochelume", 0x8A5BC0 },
	};

	// Fills the registry with the blocks of the game. A new block is one line there and one tile in
	// Render/TilePainter.cpp.
	void RegisterGameBlocks(BlockRegistry& blocks);
}
