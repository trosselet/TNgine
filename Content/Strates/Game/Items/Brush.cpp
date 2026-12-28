#include "Brush.h"

#include <algorithm>

#include <Game/Blocks/PaintedBlocks.h>
#include <Game/Render/Sprites.h>
#include <Game/World/World.h>

#include "Inventory.h"
#include "Tool.h"

namespace Strates
{
	using glm::vec3;

	namespace { vec3 Rgb(unsigned hex) { return vec3(float(hex >> 16 & 255), float(hex >> 8 & 255), float(hex & 255)) / 255.0f; } }

	std::optional<vec3> Brush::Dot(int wear) const { return Rgb(kPaintColors[std::clamp(wear, 0, Paintable::kColors - 1)].Rgb); }

	bool Brush::Use(UseContext& context) const
	{
		if (!context.Bag) return false;
		const int slot = context.Bag->Selected(), color = std::clamp(context.Bag->Held().Wear, 0, Paintable::kColors - 1);
		const glm::ivec3 at = context.Target.Block;
		if (const auto* wall = context.Target.Hit ? dynamic_cast<const Paintable*>(&context.Where.BlockAt(at)) : nullptr)
		{
			const int there = wall->ColorOf(context.Where.GetMeta(at));
			if (context.Stoops) { context.Bag->Mark(slot, there); context.Told = kPaintColors[there].Name; }
			else if (there != color) wall->Paint(context.Where, at, color);
			return false;
		}
		const int next = (color + 1) % Paintable::kColors;
		context.Bag->Mark(slot, next);
		context.Told = kPaintColors[next].Name;
		context.Pause = 0.35f;
		return false;
	}

	std::vector<Pixel> Brush::Picture(const TileSet&, int size) const { return Sprites::Draw("brush", glm::vec3(1.0f), glm::vec3(0.95f, 0.45f, 0.36f), size); }
}
