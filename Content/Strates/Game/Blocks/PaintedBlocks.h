#pragma once

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

#include <Game/Render/TileSet.h>
#include <Game/World/World.h>

#include "GameBlocks.h"
#include "ShapedBlocks.h"

namespace Strates
{
	// What the Paint Brush works on. A colour is its place in kPaintColors.
	class Paintable
	{
	public:
		static constexpr int kColors = int(std::size(kPaintColors));
		virtual ~Paintable() = default;
		virtual int ColorOf(std::uint8_t meta) const = 0;
		virtual void Paint(World& world, const glm::ivec3& at, int color) const = 0;
	};

	// One block for each colour, called `<family>_<color>`: painting it puts another one there.
	template <class Base>
	class Dyed final : public Base, public Paintable
	{
	public:
		template <typename... Args>
		Dyed(std::string family, int color, Args&&... args)
			: Base(family + '_' + kPaintColors[color].Key, std::forward<Args>(args)...), m_Family(std::move(family)), m_Color(color) {}

		int ColorOf(std::uint8_t) const override { return m_Color; }
		void Paint(World& world, const glm::ivec3& at, int color) const override { world.SetBlock(at, world.Blocks().Find(m_Family + '_' + kPaintColors[color].Key), world.GetMeta(at)); }

	private:
		std::string m_Family;
		int m_Color;
	};

	// One block for all of them: the colour is in the high bits of its meta, the four low ones are its own.
	// Its tiles are called `<family>_<color>`.
	template <class Base>
	class Painted final : public Base, public Paintable
	{
	public:
		static constexpr int kShift = 4;

		template <typename... Args>
		explicit Painted(std::string family, Args&&... args) : Base(std::forward<Args>(args)...), m_Family(std::move(family)) { this->Tile(m_Family + '_' + kPaintColors[0].Key); }

		int ColorOf(std::uint8_t meta) const override { return std::min(meta >> kShift, kColors - 1); }
		void Paint(World& world, const glm::ivec3& at, int color) const override { world.SetBlock(at, this->Id(), std::uint8_t((world.GetMeta(at) & 15) | (color << kShift))); }

		void FindTiles(TileSet& tiles) override { for (int i = 0; i < kColors; ++i) m_Tiles[std::size_t(i)] = tiles.Index(m_Family + '_' + kPaintColors[i].Key); }
		std::uint16_t BoxTile(int, int, std::uint8_t meta) const override { return m_Tiles[std::size_t(ColorOf(meta))]; }
		void Boxes(std::uint8_t meta, BoxList& out) const override { Base::Boxes(std::uint8_t(meta & 15), out); }

	private:
		std::string m_Family;
		std::array<std::uint16_t, std::size_t(kColors)> m_Tiles{};
	};

	// Half a cell: on the floor, or under the ceiling it was put against.
	class SlabBlock : public ShapedBlock
	{
	public:
		static constexpr std::uint8_t kHangs = 4;
		using ShapedBlock::ShapedBlock;
		std::uint8_t PlacedMeta(Face against, const glm::vec3&) const override { return against == Face::Down ? kHangs : std::uint8_t(0); }
		void Boxes(std::uint8_t meta, BoxList& out) const override { const float low = meta & kHangs ? 0.5f : 0.0f; out.Add({ 0.0f, low, 0.0f }, { 1.0f, low + 0.5f, 1.0f }); }
	};

	// Thin, on a floor.
	class RugBlock : public ShapedBlock
	{
	public:
		RugBlock(std::string id, std::string name) : ShapedBlock(std::move(id), std::move(name)) { m_Traits.LightLoss = 0; }
		bool CanStay(const World& world, const glm::ivec3& at) const override { return world.TopOf(at - glm::ivec3(0, 1, 0)) >= 1.0f; }
		void Boxes(std::uint8_t, BoxList& out) const override { out.Add(glm::vec3(0.0f), { 1.0f, 0.0625f, 1.0f }); }
	};
}
