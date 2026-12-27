#pragma once

#include "BlockKinds.h"

namespace Strates
{
	// Storage networks: chests and work stations that touch a cable are all reached from a terminal, as
	// long as a core is there too (Session/StorageNetwork).
	class NetworkBlock : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
		bool Links() const override { return true; }
		bool Conducts() const override { return true; }
	};

	class StorageCore final : public NetworkBlock
	{
	public:
		using NetworkBlock::NetworkBlock;
	};

	class StorageTerminal final : public NetworkBlock
	{
	public:
		using NetworkBlock::NetworkBlock;
		Station GetStation() const override { return Station::Network; }
	};

	// Thin, with an arm towards each thing it links: a bit of the meta for each face.
	class StorageCable final : public NetworkBlock
	{
	public:
		StorageCable(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override { OnSet(world, at); }
	};
}
