#pragma once

#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "TileSet.h"

namespace Strates
{
	// The small pictures of the things one carries: drawn by hand, a letter for a pixel, on the same grid as
	// the thing held in the hand (ItemModel). A drawing says where the light falls; the matter gives the
	// colours, so that one drawing does for a pickaxe of stone as for one of cobalt.
	namespace Sprites
	{
		inline constexpr int kGrid = 16;   // pixels, with the dark line around

		// `trim`: the second colour of a drawing that has one.
		std::vector<Pixel> Draw(std::string_view drawing, const glm::vec3& color, const glm::vec3& trim, int size);
		inline std::vector<Pixel> Draw(std::string_view drawing, const glm::vec3& color, int size) { return Draw(drawing, color, color, size); }

		// The one a thing has for itself, whatever its kind; `otherwise` for the rest.
		std::vector<Pixel> DrawFor(std::string_view item, std::string_view otherwise, const glm::vec3& color, int size);
		bool HasOwn(std::string_view item);

		// Only its shape, pale: what goes in a place that is still empty.
		std::vector<Pixel> Shadow(std::string_view drawing, int size);

		std::vector<std::string_view> All();
	}
}
