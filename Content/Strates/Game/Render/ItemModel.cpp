#include "ItemModel.h"

#include <algorithm>

#include <Game/Items/Archery.h>
#include <Game/Items/Inventory.h>
#include <Game/Meshing/ShapeBuilder.h>

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace
	{
		constexpr int kFine = 16;   // pixels of the picture that is cut

		// Painted large then sampled, without the dark line that surrounds the pictures.
		std::vector<Pixel> Sampled(const Item& item, const TileSet& tiles)
		{
			constexpr int kStep = 4, kLarge = kFine * kStep;
			const std::vector<Pixel> large = item.Picture(tiles, kLarge);
			std::vector<Pixel> small(std::size_t(kFine * kFine), Pixel{ 0, 0, 0, 0 });
			for (int y = 0; y < kFine; ++y)
				for (int x = 0; x < kFine; ++x)
				{
					int seen = 0;
					for (int i = 0; i < kStep * kStep; ++i)
					{
						const Pixel& pixel = large[std::size_t((y * kStep + (i / kStep + 2) % kStep) * kLarge + x * kStep + (i + 2) % kStep)];
						if (pixel.A <= 127 || int(pixel.R) + pixel.G + pixel.B < 115) continue;
						if (seen++ == 0) small[std::size_t(y * kFine + x)] = pixel;   // the nearest to the middle
					}
					if (seen < 5) small[std::size_t(y * kFine + x)].A = 0;
				}
			return small;
		}

		// A block as it stands in the world. Empty for those that are drawn as blades (plants).
		std::vector<ItemModel::Piece> Built(const Block& block)
		{
			const BlockTraits& traits = block.Traits();
			std::vector<ShapeBuilder::Seen> seen;
			if (traits.FullCube) seen.push_back({ { vec3(0.0f), vec3(1.0f) }, traits.Tiles });
			else
			{
				SectionMesh unused;
				ShapeBuilder shape(unused);
				shape.Record(nullptr, &seen);
				ShapeBuilder::Cell cell;
				cell.Open.fill(true);
				shape.Begin(cell, traits.Pass);
				block.BuildShape(shape, block.PictureMeta());
			}
			std::vector<ItemModel::Piece> out;
			const float glow = traits.LightEmitted > 0 ? 0.35f + 0.04f * float(traits.LightEmitted) : 0.0f;
			const vec3 plants(0.42f, 0.82f, 0.68f);   // of the first country, as in the bag
			for (const ShapeBuilder::Seen& box : seen)
			{
				const vec3 low = box.Box.Low - 0.5f, high = box.Box.High - 0.5f;
				const std::uint16_t top = box.Tiles[std::size_t(Face::Up)], side = box.Tiles[std::size_t(Face::East)];
				const vec3 tint = traits.Tinted ? plants : vec3(1.0f);
				out.push_back({ low, high, tint, side, true, glow });
				if (top != side) out.push_back({ { low.x - 0.004f, high.y - 0.004f, low.z - 0.004f }, high + 0.006f, tint, top, true, glow });
			}
			return out;
		}
	}

	std::vector<ItemModel::Piece> ItemModel::Cut(const std::vector<Pixel>& picture, int size, std::uint16_t plain, float thick)
	{
		const auto color = [&](int x, int y) { const Pixel& p = picture[std::size_t(y * size + x)]; return vec3(p.R, p.G, p.B) / 255.0f; };
		std::vector<Piece> pieces;
		// The more boxes it would take, the closer colours count as one.
		for (float same = 0.05f; ; same += 0.08f)
		{
			pieces.clear();
			std::vector<bool> done(picture.size());
			const auto fits = [&](int x, int y, const vec3& first) { const std::size_t i = std::size_t(y * size + x); return !done[i] && picture[i].A > 127 && glm::length(color(x, y) - first) < same; };
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
				{
					if (done[std::size_t(y * size + x)] || picture[std::size_t(y * size + x)].A <= 127) continue;
					const vec3 first = color(x, y);
					int right = x + 1, down = y + 1;
					while (right < size && fits(right, y, first)) ++right;
					const auto row = [&](int at) { for (int i = x; i < right; ++i) if (!fits(i, at, first)) return false; return true; };
					while (down < size && row(down)) ++down;
					for (int j = y; j < down; ++j) for (int i = x; i < right; ++i) done[std::size_t(j * size + i)] = true;
					const vec2 low = vec2(float(x), float(size - down)) / float(size) - 0.5f, high = vec2(float(right), float(size - y)) / float(size) - 0.5f;
					pieces.push_back({ vec3(low, -thick * 0.5f), vec3(high, thick * 0.5f), first, plain });
				}
			if (pieces.size() <= kMostPieces || same > 2.0f) break;
		}
		if (pieces.size() > kMostPieces) pieces.resize(kMostPieces);
		return pieces;
	}

	ItemModel ItemModel::Of(const Item& item, const TileSet& tiles, std::uint16_t plain)
	{
		ItemModel model;
		if (const auto* block = dynamic_cast<const BlockItem*>(&item))
		{
			model.Is = Kind::Block;
			model.Pieces = Built(block->Builds());
			if (!model.Pieces.empty()) return model;
		}
		model.Is = dynamic_cast<const Bow*>(&item) ? Kind::Bow : item.Lifetime() > 0 && item.Guards() <= 0.0f ? Kind::Tool : Kind::Flat;
		model.Pieces = Cut(Sampled(item, tiles), kFine, plain, 1.0f / float(kFine));
		if (model.Pieces.empty()) model.Pieces = Cut(item.Picture(tiles, kFine), kFine, plain, 1.0f / float(kFine));
		return model;
	}

	const ItemModel& ItemModels::Of(const Item& item) const
	{
		const auto made = m_Made.find(&item);
		return made != m_Made.end() ? made->second : m_Made.emplace(&item, ItemModel::Of(item, *m_Tiles, m_Plain)).first->second;
	}

	void ItemModels::PlacePlate(const Item& item, const vec3& origin, const glm::mat3& turn, float sky, float lamp, std::vector<BodyPart>& out) const
	{
		const std::vector<ItemModel::Piece>& pieces = Of(item).Pieces;
		if (pieces.empty()) return;
		vec3 sum(0.0f);
		float share = 0.0f;
		for (const ItemModel::Piece& piece : pieces) { const vec3 side = piece.High - piece.Low; sum += piece.Color * side.x * side.y; share += side.x * side.y; }
		BodyPart plate;
		plate.Center = origin;
		plate.Half = vec3(0.17f, 0.17f, 0.02f);
		plate.Turn = turn;
		plate.Color = pieces[0].Textured ? pieces[0].Color : sum / std::max(share, 0.001f);
		plate.Tile = pieces[0].Textured ? pieces[0].Tile : m_Plain;
		plate.Sky = sky;
		plate.Lamp = lamp;
		out.push_back(plate);
	}

	void ItemModels::Place(const Item& item, const vec3& origin, const glm::mat3& turn, float size, float sky, float lamp, std::vector<BodyPart>& out) const
	{
		for (const ItemModel::Piece& piece : Of(item).Pieces)
		{
			BodyPart part;
			part.Center = origin + turn * ((piece.Low + piece.High) * 0.5f * size);
			part.Half = (piece.High - piece.Low) * 0.5f * size;
			part.Turn = turn;
			part.Color = piece.Color;
			part.Tile = piece.Tile;
			part.Grain = piece.Textured ? 1.0f / size : 0.0f;
			part.Glow = piece.Glow;
			part.Sky = sky;
			part.Lamp = lamp;
			out.push_back(part);
		}
	}
}
