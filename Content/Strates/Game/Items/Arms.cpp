#include "Arms.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	std::vector<Pixel> Spear::Picture(const TileSet&, int size) const { return Sprites::Draw("spear", Color(), size); }

	std::vector<Pixel> Dagger::Picture(const TileSet&, int size) const { return Sprites::Draw("dagger", Color(), size); }

	std::vector<Pixel> Maul::Picture(const TileSet&, int size) const { return Sprites::Draw("maul", Color(), size); }
}
