#include "Buckler.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	std::vector<Pixel> Buckler::Picture(const TileSet&, int size) const { return Sprites::Draw("shield", m_Color, m_Rim, size); }
}
