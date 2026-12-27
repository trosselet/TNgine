#pragma once

#include "SignalBlocks.h"

namespace Strates
{
	// Blocks that work by themselves (Session/Freight does the work). One rule for all of them: they run,
	// and a signal that touches them stops them.
	class MachineBlock : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
		static bool Stopped(const World& world, const glm::ivec3& at)
		{
			for (int face = 0; face < kFaces; ++face) if (CarrierBlock::Hears(world, at, Face(face))) return true;
			return false;
		}
	};

	// One that works towards the way its builder looked. Tops: "<tiles>_0" to "_3", +X, -X, +Z, -Z.
	class DirectedMachine : public MachineBlock
	{
	public:
		DirectedMachine(std::string id, std::string name, const std::string& tiles, const std::string& side) : MachineBlock(std::move(id), std::move(name))
		{
			// The six places of the table hold the four tops, the side and the bottom (FaceTile).
			Faces({ tiles + "_0", tiles + "_1", tiles + "_2", tiles + "_3", side, "appareil" });
		}
		static glm::ivec3 Way(std::uint8_t meta) { return WayOf(meta); }
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		std::uint16_t FaceTile(int face, std::uint8_t meta) const override { return m_Traits.Tiles[face == int(Face::Up) ? std::size_t(meta & 3) : face == int(Face::Down) ? 5u : 4u]; }
	};

	// Carries what is on it: things, creatures, people.
	class ConveyorBlock : public DirectedMachine
	{
	public:
		using DirectedMachine::DirectedMachine;
		// Hands things to the chests on its sides that already hold some of the same.
		virtual bool Sorts() const { return false; }
	};

	class SortingConveyor final : public ConveyorBlock
	{
	public:
		using ConveyorBlock::ConveyorBlock;
		bool Sorts() const override { return true; }
	};

	// Takes things out of the chest behind it, for what is ahead.
	class PullerBlock final : public DirectedMachine
	{
	public:
		using DirectedMachine::DirectedMachine;
	};

	// Cuts the ripe crops around it, sows them again, and hands what they gave to what stands beside it.
	class HarvesterBlock final : public MachineBlock
	{
	public:
		static constexpr int kReach = 4;
		using MachineBlock::MachineBlock;
	};

	// Makes one thing over and over, out of the chest behind it, for what is ahead. Someone shows it what to
	// make; what needs a furnace or a brewing pot needs one beside it.
	class CrafterBlock final : public DirectedMachine
	{
	public:
		using DirectedMachine::DirectedMachine;
	};

	// Lifts whoever stands above it, as high as nothing is in the way.
	class LiftBlock final : public MachineBlock
	{
	public:
		static constexpr int kHigh = 32;
		using MachineBlock::MachineBlock;
	};
}
