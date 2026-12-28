#include "Company.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	std::vector<Pixel> Collar::Picture(const TileSet&, int size) const { return Sprites::Draw("collar", m_Tint, size); }

	std::vector<Pixel> Whistle::Picture(const TileSet&, int size) const { return Sprites::Draw("whistle", glm::vec3(0.72f, 0.70f, 0.94f), size); }
}
