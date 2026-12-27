#pragma once

#include "BlockKinds.h"

namespace Strates
{
	// Signals, in Strates, are a hum that goes through stone. Blocks that carry it and touch one another
	// hum together, or not at all: they hum as soon as one of them touches something that makes it hum.

	// Carries the hum, whatever it does with it.
	class CarrierBlock : public SolidBlock
	{
	public:
		static constexpr std::size_t kMost = 600;   // blocks that hum together; more are too heavy

		using SolidBlock::SolidBlock;
		bool Carries() const override { return true; }
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override { OnSet(world, at); }
		void OnWake(World& world, const glm::ivec3& at) const override { Settle(world, at); }

		// Whether the block at `at` has hum coming through one of its faces.
		static bool Hears(const World& world, const glm::ivec3& at, Face from);

	private:
		static void Settle(World& world, const glm::ivec3& from);
	};

	// The plain one, to build with. Tiles: side silent, top humming.
	class HumstoneBlock final : public CarrierBlock
	{
	public:
		using CarrierBlock::CarrierBlock;
		bool Hums(std::uint8_t meta) const override { return meta != 0; }
		void SetHum(World& world, const glm::ivec3& at, bool hums) const override;
		std::uint16_t FaceTile(int /*face*/, std::uint8_t meta) const override { return m_Traits.Tiles[std::size_t(meta ? Face::Up : Face::East)]; }
	};

	// One of a pair of blocks, silent and humming, that take each other's place.
	class TwinBlock : public CarrierBlock
	{
	public:
		TwinBlock(std::string id, std::string name, std::string twin, bool humming) : CarrierBlock(std::move(id), std::move(name)), m_Twin(std::move(twin)), m_Humming(humming) {}
		bool Hums(std::uint8_t) const override { return m_Humming; }
		void SetHum(World& world, const glm::ivec3& at, bool hums) const override;

	private:
		std::string m_Twin;
		bool m_Humming;
	};

	// The humming half of a shutter: drawn aside, one goes through.
	class OpenShutter final : public TwinBlock
	{
	public:
		OpenShutter(std::string id, std::string name, std::string twin);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		void SetHum(World& world, const glm::ivec3& at, bool hums) const override;   // not on someone
	};

	// Struck by hand, it hums until it is struck again.
	class KnockerBlock final : public GroundedBlock
	{
	public:
		KnockerBlock(std::string id, std::string name);
		bool Usable() const override { return true; }
		void OnUsed(World& world, const glm::ivec3& at) const override;
		bool Emits(std::uint8_t meta, Face) const override { return meta != 0; }
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
	};

	// Hums under the feet.
	class TreadBlock final : public GroundedBlock
	{
	public:
		TreadBlock(std::string id, std::string name);
		void OnTouched(World& world, const glm::ivec3& at) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnWake(World& world, const glm::ivec3& at) const override;
		bool Emits(std::uint8_t meta, Face) const override { return meta != 0; }
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
	};

	// Hums, up and sideways, as long as what is under it does not.
	class HushBlock final : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override { OnSet(world, at); }
		void OnWake(World& world, const glm::ivec3& at) const override;
		bool Emits(std::uint8_t meta, Face toward) const override { return meta != 0 && toward != Face::Down; }
	};
}
