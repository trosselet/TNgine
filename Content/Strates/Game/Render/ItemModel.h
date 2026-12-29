#pragma once

#include <unordered_map>
#include <vector>

#include "BodyPart.h"
#include "TileSet.h"

namespace Strates
{
	class Item;

	// What an item looks like as a thing, wherever it is held: blocks with the shape they have in the world,
	// all else its picture given some thickness. In a cell of side 1 around the middle, y up.
	struct ItemModel
	{
		// In the picture of a bow: where it shoots, its length, its side.
		static glm::mat3 BowAxes() { return { glm::vec3(-0.70711f, 0.70711f, 0.0f), glm::vec3(0.70711f, 0.70711f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f) }; }
		enum class Kind { Block, Tool, Bow, Flat };   // a tool is held by the foot of its picture, lower left
		struct Piece
		{
			glm::vec3 Low, High, Color;
			std::uint16_t Tile = 0;
			bool Textured = false;               // shows its tile as a block does; else a plain colour
			float Glow = 0.0f;
		};

		Kind Is = Kind::Flat;
		std::vector<Piece> Pieces;

		static constexpr std::size_t kMostPieces = 110;
		static ItemModel Of(const Item& item, const TileSet& tiles, std::uint16_t plain);
		// A picture cut in a few boxes, `thick` deep.
		static std::vector<Piece> Cut(const std::vector<Pixel>& picture, int size, std::uint16_t plain, float thick);
	};

	// Those already made.
	class ItemModels
	{
	public:
		ItemModels() = default;
		explicit ItemModels(TileSet& tiles) : m_Tiles(&tiles), m_Plain(tiles.Index("lueur")) {}
		const ItemModel& Of(const Item& item) const;
		// Its boxes, in the world: `origin` is where the middle of its cell goes.
		void Place(const Item& item, const glm::vec3& origin, const glm::mat3& turn, float size, float sky, float lamp, std::vector<BodyPart>& out) const;
		// A single plate of its colour, when there are too many to show them whole.
		void PlacePlate(const Item& item, const glm::vec3& origin, const glm::mat3& turn, float sky, float lamp, std::vector<BodyPart>& out) const;

	private:
		const TileSet* m_Tiles = nullptr;
		std::uint16_t m_Plain = 0;
		mutable std::unordered_map<const Item*, ItemModel> m_Made;
	};
}
