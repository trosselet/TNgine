#include "Brush.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/PaintedBlocks.h>
#include <Game/World/World.h>

#include "Inventory.h"
#include "Tool.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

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

	std::vector<Pixel> Brush::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// Slanted: a handle, a ring, and hair that comes to a point.
			const float along = (p.x - p.y) * 0.7071f, across = (p.x + p.y) * 0.7071f;
			if (along < 0.05f && along > -1.0f && std::abs(across) < 0.09f + 0.04f * std::sin(along * 3.0f)) return across < 0.0f ? vec3(0.74f, 0.48f, 0.36f) : vec3(0.56f, 0.34f, 0.30f);
			if (along >= 0.05f && along < 0.25f && std::abs(across) < 0.17f) return across < 0.0f ? vec3(0.90f, 0.88f, 0.94f) : vec3(0.66f, 0.64f, 0.74f);
			if (along >= 0.25f && along < 0.95f && std::abs(across) < 0.24f * std::sqrt(std::max(0.0f, 1.0f - (along - 0.25f) / 0.70f))) return along > 0.6f ? vec3(0.95f, 0.45f, 0.36f) : vec3(0.98f, 0.90f, 0.74f);
			return vec3(-1.0f);
		});
	}
}
