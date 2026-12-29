#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Base/Types.h>

namespace Strates
{
	class World;
	class ShapeBuilder;
	class Random;
	class BlockRegistry;
	class TileSet;

	enum class RenderPass : std::uint8_t { Opaque, Cutout, Translucent };

	// What the inner loops (mesher, light, collisions) read about a block: a flat table, no virtual call.
	struct BlockTraits
	{
		bool Visible = true;          // has a mesh at all
		bool FullCube = true;         // six flat faces, built by the mesher's fast path
		bool HidesNeighbours = true;  // covers the faces that touch it, and darkens corners
		bool HidesItself = false;     // no faces between two of the same (water, glass)
		bool Solid = true;            // stops bodies
		bool Targetable = true;       // can be aimed at
		bool Replaceable = false;     // building there takes its place (tufts, water)
		bool Fluid = false;
		bool Hot = false;             // burns who is in it (molten glass)
		bool Wet = false;             // stands in the water of its cell, and leaves it there (WetBlock)
		bool Layered = false;         // solid up to a quarter of its cell for each layer: meta + 1 of them (LayerBlock)
		bool Shaped = false;          // solid where its boxes are (Block::Boxes)
		bool Tall = false;            // shaped, and half a cell too high to be jumped over
		bool Climbs = false;          // a ladder
		bool Springs = false;         // throws back up who falls on it
		bool Blows = false;           // lifts who stands over it, as high as `Lifts`
		std::uint8_t Lifts = 0;       // how many blocks up its warm air holds a wing
		bool Ticks = false;           // changes by itself, a little at a time (OnTick)
		bool Tinted = false;          // coloured by the climate
		std::uint8_t Turned = 0;      // the faces, a bit each in Face order, whose tile lies any way round
		std::uint8_t LightLoss = kMaxLight;   // light lost going through it
		std::uint8_t LightEmitted = 0;
		RenderPass Pass = RenderPass::Opaque;
		std::array<std::uint16_t, kFaces> Tiles = {};   // in Face order
	};

	// Part of a cell, 0..1.
	struct CellBox { glm::vec3 Low, High; };

	class BoxList
	{
	public:
		void Add(const glm::vec3& low, const glm::vec3& high) { if (m_Count < m_Boxes.size()) m_Boxes[m_Count++] = { low, high }; }
		const CellBox* begin() const { return m_Boxes.data(); }
		const CellBox* end() const { return m_Boxes.data() + m_Count; }

	private:
		std::array<CellBox, 10> m_Boxes;
		std::size_t m_Count = 0;
	};

	// The four ways a block can be turned, in the two lowest bits of a meta: +X, -X, +Z, -Z.
	inline glm::ivec3 WayOf(std::uint8_t meta) { static const glm::ivec3 ways[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } }; return ways[meta & 3]; }
	inline std::uint8_t FacingOf(const glm::vec3& looks) { return std::uint8_t(glm::abs(looks.x) > glm::abs(looks.z) ? (looks.x > 0.0f ? 0 : 1) : looks.z > 0.0f ? 2 : 3); }

	// What a block is made of: each tool works one kind of matter.
	enum class Matter : std::uint8_t { Other, Rock, Fibre, Earth };

	// Where layers are assembled (Items/Recipe.h).
	enum class Station : std::uint8_t { Hand, Press, Hearth, Shelf, Fold, Trade, Ward, Still, Errand, Temper, Network, Rest, Note, Trough, Lock, Pot, Way, Kiln, Home, Barter, Lookout, Zipline, Barrel, Stand, Mend };   // Mend repairs (Items/Repairs.h), Stand shows one thing (Session/Stands.h), Home invites someone to live there and Barter is with them (Session/Lodgings.h), Trough feeds those kept around it (Session/Herds.h), Shelf keeps things, Fold and Kiln lead to other worlds, Lookout shows the land around, Zipline holds ropes (Vehicles/Ziplines.h), Barrel keeps a lot of one thing (Session/Barrels.h), Trade is with a Pedlar, Ward wakes those who keep a reliquary

	// Those that keep things, for whatever takes some or brings some.
	inline bool KeepsThings(Station station) { return station == Station::Shelf || station == Station::Barrel; }

	// What a broken block leaves.
	struct Drop
	{
		std::string Item;   // empty: nothing
		int Count = 1;
	};

	// A block that has just been broken: its cell is already empty.
	struct BrokenBlock
	{
		const World& Where;
		glm::ivec3 At;
		std::uint8_t Meta = 0;
	};

	// A kind of block. One shared, constant instance per kind: what differs from cell to cell is in the
	// cell's `meta` byte. Derive from it (BlockKinds.h) to give a block its own shape or behaviour.
	class Block
	{
	public:
		Block(std::string id, std::string name) : m_Key(std::move(id)), m_Name(std::move(name)) {}
		virtual ~Block() = default;

		const std::string& Key() const { return m_Key; }     // never changes: saves refer to it
		const std::string& Name() const { return m_Name; }   // shown to the player
		BlockId Id() const { return m_Id; }
		const BlockTraits& Traits() const { return m_Traits; }
		float Hardness() const { return m_Hardness; }        // seconds to break by hand (< 0: never)
		Matter GetMatter() const { return m_Matter; }
		int Grade() const { return m_Grade; }

		// ---- Description, chained at registration ----
		Block& Tile(const std::string& all) { m_TileNames.fill(all); return *this; }
		Block& Tiles(const std::string& top, const std::string& side, const std::string& bottom);
		Block& Faces(std::array<std::string, kFaces> tiles) { m_TileNames = std::move(tiles); return *this; }   // in Face order
		Block& Hard(float seconds) { m_Hardness = seconds; return *this; }
		Block& Glow(int light) { m_Traits.LightEmitted = std::uint8_t(light); return *this; }
		// Its tile has no direction: turned at random from one block to the next, on its top or on all its faces.
		Block& Strewn(bool everywhere = true) { m_Traits.Turned = everywhere ? 0x3F : std::uint8_t(1 << int(Face::Up)); return *this; }
		Block& Tint() { m_Traits.Tinted = true; return *this; }
		// Worked faster by the tools of its matter; from grade 1, leaves nothing without a tool of that grade.
		Block& Of(Matter matter, int grade = 0) { m_Matter = matter; m_Grade = grade; return *this; }
		Block& Drops(std::string item, int count = 1) { m_Drop = { std::move(item), count }; m_DropsItself = false; return *this; }

		// Sometimes something more, for blocks that leave the same thing each time.
		Block& Also(std::string item, float chance) { m_Extra = std::move(item); m_Luck = chance; return *this; }

		const std::array<std::string, kFaces>& TileNames() const { return m_TileNames; }

		// ---- Behaviour ----
		virtual Drop GetDrop() const { return m_DropsItself ? Drop{ m_Key, 1 } : m_Drop; }
		// All that it leaves, when that depends on luck or on where it was.
		virtual std::vector<Drop> Leaves(const BrokenBlock& /*broken*/, Random& dice) const
		{
			std::vector<Drop> out{ GetDrop() };
			if (m_Luck > 0.0f && dice.Chance(m_Luck)) out.push_back({ m_Extra, 1 });
			return out;
		}
		// The meta of a block put against the face `against` of another, by someone who looks that way.
		virtual std::uint8_t PlacedMeta(Face /*against*/, const glm::vec3& /*looks*/) const { return 0; }
		// Opened by the use button when it is not Hand.
		virtual Station GetStation() const { return Station::Hand; }
		virtual bool CanStay(const World& /*world*/, const glm::ivec3& /*at*/) const { return true; }
		// Before it is there.
		// Said to who tries to put it where it cannot stay; empty: nothing.
		virtual const char* Needs() const { return ""; }
		virtual bool CanBePut(const World& world, const glm::ivec3& at, std::uint8_t /*meta*/) const { return CanStay(world, at); }
		// What fills its cell, for those that are Shaped.
		virtual void Boxes(std::uint8_t /*meta*/, BoxList& out) const { out.Add(glm::vec3(0.0f), glm::vec3(1.0f)); }
		// The tile on a face of one of its boxes, counted in the order of Boxes().
		virtual std::uint16_t BoxTile(int /*box*/, int face, std::uint8_t /*meta*/) const { return m_Traits.Tiles[std::size_t(face)]; }
		virtual std::uint8_t PictureMeta() const { return 0; }   // as it is shown in the bag
		virtual void OnNeighbourChanged(World& world, const glm::ivec3& at) const;
		// Just put there, or its meta changed (not when it comes with the land or from a save).
		virtual void OnSet(World& /*world*/, const glm::ivec3& /*at*/) const {}
		// The moment asked for with World::Wake has come.
		virtual void OnWake(World& /*world*/, const glm::ivec3& /*at*/) const {}
		// Something alive stands in its cell.
		virtual void OnTouched(World& /*world*/, const glm::ivec3& /*at*/) const {}
		// Answers the use button itself (OnUsed) rather than being built against.
		virtual bool Usable() const { return false; }
		virtual void OnUsed(World& /*world*/, const glm::ivec3& /*at*/) const {}

		// ---- The hum (SignalBlocks.h) ----
		virtual bool Carries() const { return false; }                      // passes it on to all it touches
		virtual bool Hums(std::uint8_t /*meta*/) const { return false; }     // for those that carry: hums now
		virtual void SetHum(World& /*world*/, const glm::ivec3& /*at*/, bool /*hums*/) const {}
		virtual bool Emits(std::uint8_t /*meta*/, Face /*toward*/) const { return false; }   // makes it by itself

		// ---- Storage networks (NetworkBlocks.h) ----
		virtual bool Links() const { return false; }      // a cable that touches it reaches it
		virtual bool Conducts() const { return false; }   // and goes on through it

		// Now and then, for the blocks that Tick (RandomTicks).
		virtual void OnTick(World& /*world*/, const glm::ivec3& /*at*/, Random& /*dice*/) const {}
		// A plant that grows, and what feeding it does: one step further, if it can.
		virtual bool Grows() const { return false; }
		virtual bool Feed(World& /*world*/, const glm::ivec3& /*at*/, Random& /*dice*/) const { return false; }
		// Before anything is drawn: looks up the tiles it needs besides its six.
		virtual void FindTiles(TileSet& /*tiles*/) {}
		// The tile of a face for this meta (full cubes).
		virtual std::uint16_t FaceTile(int face, std::uint8_t /*meta*/) const { return m_Traits.Tiles[std::size_t(face)]; }
		// The meta it has where it lies in that rock, when it takes its look from it (OreBlock).
		virtual std::uint8_t MetaIn(const Block& /*rock*/) const { return 0; }
		// The mesh of a block that is not a full cube.
		virtual void BuildShape(ShapeBuilder& /*shape*/, std::uint8_t /*meta*/) const {}

	protected:
		BlockTraits m_Traits;

	private:
		friend class BlockRegistry;
		std::string m_Key, m_Name;
		std::array<std::string, kFaces> m_TileNames;
		Drop m_Drop;
		bool m_DropsItself = true;
		std::string m_Extra;
		float m_Luck = 0.0f;
		float m_Hardness = 1.0f;
		Matter m_Matter = Matter::Other;
		int m_Grade = 0;
		BlockId m_Id = kAir;
	};
}
