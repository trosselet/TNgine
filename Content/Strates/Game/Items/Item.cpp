#include "Item.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <Game/Blocks/BlockKinds.h>
#include <Game/Render/Sprites.h>
#include <Game/World/World.h>

namespace Strates
{
	bool BlockItem::Use(UseContext& context) const
	{
		if (!context.Target.Hit) return false;
		World& world = context.Where;
		const auto grows = [&](const glm::ivec3& cell) { return m_Block.Traits().Layered && world.GetBlock(cell) == m_Block.Id() && world.GetMeta(cell) + 1 < LayerBlock::kMost; };
		const bool inPlace = world.TraitsAt(context.Target.Block).Replaceable || (context.Target.Side == Face::Up && grows(context.Target.Block));
		const glm::ivec3 at = inPlace ? context.Target.Block : context.Target.Block + FaceNormal(context.Target.Side);
		if (!world.IsLoaded(at) || (!world.TraitsAt(at).Replaceable && !grows(at))) return false;
		const std::uint8_t meta = grows(at) ? std::uint8_t(world.GetMeta(at) + 1) : m_Block.PlacedMeta(context.Target.Side, context.Forward);
		if (m_Block.Traits().Solid)
		{
			BoxList boxes;
			if (m_Block.Traits().Layered) boxes.Add(glm::vec3(0.0f), { 1.0f, LayerBlock::Height(meta), 1.0f });
			else m_Block.Boxes(meta, boxes);
			for (const CellBox& box : boxes)
				if (glm::all(glm::lessThan(context.BodyLow, glm::vec3(at) + box.High)) && glm::all(glm::greaterThan(context.BodyHigh, glm::vec3(at) + box.Low))) return false;
		}
		if (!m_Block.CanBePut(world, at, meta))
		{
			context.Told = m_Block.Needs();
			return false;
		}
		context.BuiltAt = at;
		return world.SetBlock(at, m_Block.Id(), meta);
	}

	std::vector<Pixel> BlockItem::Picture(const TileSet& tiles, int size) const
	{
		if (Sprites::HasOwn(Key())) return Sprites::DrawFor(Key(), "seeds", glm::vec3(1.0f), size);   // seeds are not what they become
		std::vector<Pixel> out(std::size_t(size) * size, Pixel{ 0, 0, 0, 0 });
		const BlockTraits& traits = m_Block.Traits();
		auto sample = [&](Face face, float u, float v, float shade, int box = -1)
		{
			const TilePixels& pixels = tiles.Pixels(box < 0 ? traits.Tiles[std::size_t(face)] : m_Block.BoxTile(box, int(face), m_Block.PictureMeta()));
			const int x = std::clamp(int(u * kTileSize), 0, kTileSize - 1), y = std::clamp(int(v * kTileSize), 0, kTileSize - 1);
			Pixel p = pixels[std::size_t(y) * kTileSize + x];
			// The colour of the plants in the first country.
			const glm::vec3 tint = traits.Tinted && (traits.Pass != RenderPass::Opaque || p.A == 255) ? glm::vec3(0.42f, 0.82f, 0.68f) : glm::vec3(1.0f);
			p.R = std::uint8_t(float(p.R) * shade * tint.r); p.G = std::uint8_t(float(p.G) * shade * tint.g); p.B = std::uint8_t(float(p.B) * shade * tint.b);
			return p;
		};
		BoxList boxes;
		if (traits.Shaped) m_Block.Boxes(m_Block.PictureMeta(), boxes);
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
			{
				const float px = (float(x) + 0.5f) / float(size) * 2.0f - 1.0f, py = (float(y) + 0.5f) / float(size) * 2.0f - 1.0f;
				Pixel& pixel = out[std::size_t(y) * size + x];
				if (traits.Shaped)   // its boxes, seen from the same corner as the cubes
				{
					const float sum = (py + 0.92f + 0.92f) / 0.46f, across = px / 0.92f;
					const glm::vec3 from((sum + across) * 0.5f, 2.0f, (sum - across) * 0.5f);   // going to (-1, -1, -1)
					float nearest = 1e9f;
					int i = -1;
					for (const CellBox& box : boxes)
					{
						++i;
						const glm::vec3 in = from - box.High, out = from - box.Low;
						const float enter = std::max({ in.x, in.y, in.z });
						if (enter >= std::min({ out.x, out.y, out.z }) || enter >= nearest) continue;
						nearest = enter;
						const glm::vec3 p = glm::clamp(from - enter, 0.0f, 0.999f);
						pixel = enter == in.y ? sample(Face::Up, p.x, p.z, 1.0f, i) : enter == in.x ? sample(Face::East, p.z, 1.0f - p.y, 0.64f, i) : sample(Face::South, p.x, 1.0f - p.y, 0.82f, i);
					}
					continue;
				}
				if (!traits.FullCube) {
 pixel = sample(Face::East, px * 0.5f + 0.5f, py * 0.5f + 0.5f, 1.0f); continue; }
				// Seen from a corner: the top is a diamond, the two sides hang from it.
				constexpr float kWide = 0.92f, kDeep = 0.46f, kTall = 0.92f, kTop = -0.92f;
				const float across = px / kWide, side = std::abs(across);
				if (side >= 1.0f) continue;
				const float back = kTop + kDeep * side, front = kTop + kDeep * (2.0f - side);
				if (py >= back && py < front)
				{
					const float depth = (py - kTop) / kDeep;   // 0 at the back corner, 2 at the front one
					pixel = sample(Face::Up, (depth + across) * 0.5f, (depth - across) * 0.5f, 1.0f);
				}
				else if (py >= front && py < front + kTall)
				{
					const float v = (py - front) / kTall;
					pixel = across < 0.0f ? sample(Face::South, across + 1.0f, v, 0.82f) : sample(Face::East, across, v, 0.64f);
				}
			}
		return out;
	}

	void ItemRegistry::AddBlocks(const BlockRegistry& blocks)
	{
		for (std::size_t id = 1; id < blocks.Count(); ++id)
		{
			const Block& block = blocks.Get(BlockId(id));
			if (block.Hardness() >= 0.0f) Add<BlockItem>(block);
		}
	}

	const Item& ItemRegistry::Insert(std::unique_ptr<Item> item)
	{
		if (!m_ByKey.emplace(item->Key(), ItemId(m_Items.size())).second) throw std::runtime_error("two items are called " + item->Key());
		item->m_Id = ItemId(m_Items.size());
		m_Items.push_back(std::move(item));
		return *m_Items.back();
	}

	const Item* ItemRegistry::Find(std::string_view key) const
	{
		const auto it = m_ByKey.find(std::string(key));
		return it != m_ByKey.end() ? m_Items[it->second].get() : nullptr;
	}
}
