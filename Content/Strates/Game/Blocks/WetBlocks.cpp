#include "WetBlocks.h"

#include <Game/Base/Noise.h>
#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	WetBlock::WetBlock(std::string id, std::string name) : Block(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.Fluid = m_Traits.Wet = true;
		m_Traits.LightLoss = 1;   // as the water
		m_Traits.Pass = RenderPass::Cutout;
	}

	bool WetBlock::CanStay(const World& world, const glm::ivec3& at) const { return world.TopOf(at - glm::ivec3(0, 1, 0)) >= 1.0f; }

	bool WetBlock::CanBePut(const World& world, const glm::ivec3& at, std::uint8_t) const
	{
		return world.TraitsAt(at).Fluid && world.GetMeta(at) == 0 && CanStay(world, at);
	}

	void SeaPlant::BuildShape(ShapeBuilder& shape, std::uint8_t) const 
	{
		if (m_Climbs) shape.Stem(m_Traits.Tiles[std::size_t(Face::East)], m_Traits.Tiles[std::size_t(Face::Up)]);
		else shape.Cross(m_Traits.Tiles[0], m_Height);
	}

	bool SeaPlant::CanStay(const World& world, const glm::ivec3& at) const
	{
		return (m_Climbs && world.GetBlock(at - glm::ivec3(0, 1, 0)) == Id()) || WetBlock::CanStay(world, at);
	}

	ShellBlock::ShellBlock(std::string id, std::string name) : WetBlock(std::move(id), std::move(name)) { m_Traits.Pass = RenderPass::Opaque; }

	void ShellBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		std::array<std::uint16_t, kFaces> pearl;
		pearl.fill(m_Traits.Tiles[std::size_t(Face::Up)]);
		std::array<std::uint16_t, kFaces> shell;
		shell.fill(m_Traits.Tiles[std::size_t(Face::East)]);
		shape.Box({ 0.1875f, 0.0f, 0.1875f }, { 0.8125f, 0.1875f, 0.8125f }, shell, 0);
		shape.Box({ 0.375f, 0.1875f, 0.4375f }, { 0.625f, 0.4375f, 0.6875f }, pearl);
		shape.Box({ 0.1875f, 0.1875f, 0.125f }, { 0.8125f, 0.6875f, 0.25f }, shell, 0);
	}

	std::vector<Drop> ShellBlock::Leaves(const BrokenBlock&, Random& dice) const { return { { "perle", dice.Chance(0.25f) ? 2 : 1 } }; }
}
