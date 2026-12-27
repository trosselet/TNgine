#include "SignalBlocks.h"

#include <set>
#include <tuple>

#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		constexpr float kSoon = 0.05f, kHushDelay = 0.2f, kTreadDelay = 0.6f;
		constexpr Face Opposite(int face) { return Face(face ^ 1); }
	}

	// ---- Carriers ----
	void CarrierBlock::OnSet(World& world, const glm::ivec3& at) const { world.Wake(at, kSoon); }

	bool CarrierBlock::Hears(const World& world, const glm::ivec3& at, Face from)
	{
		const glm::ivec3 next = at + FaceNormal(from);
		const Block& block = world.BlockAt(next);
		const std::uint8_t meta = world.GetMeta(next);
		return block.Emits(meta, Opposite(int(from))) || (block.Carries() && block.Hums(meta));
	}

	void CarrierBlock::Settle(World& world, const glm::ivec3& from)
	{
		const auto order = [](const glm::ivec3& a, const glm::ivec3& b) { return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z); };
		std::set<glm::ivec3, decltype(order)> seen(order);
		std::vector<glm::ivec3> all{ from };
		seen.insert(from);
		bool hums = false;
		for (std::size_t i = 0; i < all.size(); ++i)
			for (int face = 0; face < kFaces; ++face)
			{
				const glm::ivec3 at = all[i], next = at + FaceNormal(face);
				if (!world.IsLoaded(next)) return;   // the rest of it is not there: it stays as it is
				const Block& block = world.BlockAt(next);
				if (!block.Carries()) { hums |= block.Emits(world.GetMeta(next), Opposite(face)); continue; }
				if (!seen.insert(next).second) continue;
				if (all.size() >= kMost) return;
				all.push_back(next);
			}
		for (const glm::ivec3& at : all)
			if (const Block& block = world.BlockAt(at); block.Hums(world.GetMeta(at)) != hums) block.SetHum(world, at, hums);
		// They woke one another, and there is nothing left to do but for those that could not change.
		for (const glm::ivec3& at : all)
		{
			world.Forget(at);
			if (world.BlockAt(at).Hums(world.GetMeta(at)) != hums) world.Wake(at, kTreadDelay);
		}
	}

	void HumstoneBlock::SetHum(World& world, const glm::ivec3& at, bool hums) const { world.SetBlock(at, Id(), hums ? 1 : 0); }
	void TwinBlock::SetHum(World& world, const glm::ivec3& at, bool) const { world.SetBlock(at, world.Blocks().Find(m_Twin)); }

	OpenShutter::OpenShutter(std::string id, std::string name, std::string twin) : TwinBlock(std::move(id), std::move(name), std::move(twin), true)
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void OpenShutter::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		for (int corner = 0; corner < 4; ++corner)   // folded into its four corners
		{
			const glm::vec3 low(corner & 1 ? 0.875f : 0.0f, 0.0f, corner & 2 ? 0.875f : 0.0f);
			shape.Box(low, low + glm::vec3(0.125f, 1.0f, 0.125f), m_Traits.Tiles, 0);
		}
	}

	void OpenShutter::SetHum(World& world, const glm::ivec3& at, bool hums) const
	{
		if (!world.Occupied || !world.Occupied(at)) TwinBlock::SetHum(world, at, hums);
	}

	// ---- What makes it hum ----
	KnockerBlock::KnockerBlock(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void KnockerBlock::OnUsed(World& world, const glm::ivec3& at) const { world.SetBlock(at, Id(), world.GetMeta(at) ? 0 : 1); }

	void KnockerBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Box({ 0.25f, 0.0f, 0.25f }, { 0.75f, 0.1875f, 0.75f }, m_Traits.Tiles, 0);
		const float up = meta ? 0.1875f : 0.5f;   // struck: down on its base
		shape.Box({ 0.4375f, 0.1875f, 0.4375f }, { 0.5625f, up + 0.0625f, 0.5625f }, m_Traits.Tiles, 0);
		std::array<std::uint16_t, kFaces> head;
		head.fill(m_Traits.Tiles[std::size_t(Face::Up)]);
		shape.Box({ 0.3125f, up, 0.3125f }, { 0.6875f, up + 0.25f, 0.6875f }, head, meta ? std::uint32_t(VoxelGlows) : 0u);
	}

	TreadBlock::TreadBlock(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void TreadBlock::OnTouched(World& world, const glm::ivec3& at) const { if (!world.GetMeta(at)) world.SetBlock(at, Id(), 1); }
	void TreadBlock::OnSet(World& world, const glm::ivec3& at) const { if (world.GetMeta(at)) world.Wake(at, kTreadDelay); }
	void TreadBlock::OnWake(World& world, const glm::ivec3& at) const
	{
		if (world.Occupied && world.Occupied(at)) world.Wake(at, kTreadDelay);
		else if (world.GetMeta(at)) world.SetBlock(at, Id(), 0);
	}

	void TreadBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Box({ 0.0625f, 0.0f, 0.0625f }, { 0.9375f, meta ? 0.0625f : 0.125f, 0.9375f }, m_Traits.Tiles, meta ? std::uint32_t(VoxelGlows) : 0u);
	}

	void HushBlock::OnSet(World& world, const glm::ivec3& at) const { world.Wake(at, kHushDelay); }
	void HushBlock::OnWake(World& world, const glm::ivec3& at) const
	{
		const std::uint8_t hums = CarrierBlock::Hears(world, at, Face::Down) ? 0 : 1;
		if (hums != world.GetMeta(at)) world.SetBlock(at, Id(), hums);
	}
}
