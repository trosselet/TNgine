#include "BlockKinds.h"

#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	Block& Block::Tiles(const std::string& top, const std::string& side, const std::string& bottom)
	{
		m_TileNames.fill(side);
		m_TileNames[std::size_t(Face::Up)] = top;
		m_TileNames[std::size_t(Face::Down)] = bottom;
		return *this;
	}

	void Block::OnNeighbourChanged(World& world, const glm::ivec3& at) const
	{
		if (!CanStay(world, at)) world.Break(at);
	}

	EmptyBlock::EmptyBlock() : Block("vide", "Vide")
	{
		m_Traits.Visible = m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = m_Traits.Targetable = false;
		m_Traits.Replaceable = true;
		m_Traits.LightLoss = 0;
	}

	std::uint16_t PillarBlock::FaceTile(int face, std::uint8_t meta) const
	{
		const int axis = meta == 0 ? 1 : meta == 1 ? 0 : 2;   // meta 0: upright
		return m_Traits.Tiles[std::size_t(face / 2 == axis ? Face::Up : Face::East)];
	}

	FoliageBlock::FoliageBlock(std::string id, std::string name) : SolidBlock(std::move(id), std::move(name))
	{
		m_Traits.HidesNeighbours = false;
		m_Traits.HidesItself = true;   // no inner leaves: far fewer triangles
		m_Traits.LightLoss = 1;
		m_Traits.Pass = RenderPass::Cutout;
	}

	GlassBlock::GlassBlock(std::string id, std::string name) : SolidBlock(std::move(id), std::move(name))
	{
		m_Traits.HidesNeighbours = false;
		m_Traits.HidesItself = true;
		m_Traits.LightLoss = 0;
		m_Traits.Pass = RenderPass::Cutout;
	}

	bool GroundedBlock::CanStay(const World& world, const glm::ivec3& at) const
	{
		return world.TraitsAt(at - glm::ivec3(0, 1, 0)).Solid;
	}

	PlantBlock::PlantBlock(std::string id, std::string name, float height) : GroundedBlock(std::move(id), std::move(name)), m_Height(height)
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.Replaceable = true;
		m_Traits.LightLoss = 0;
		m_Traits.Pass = RenderPass::Cutout;
	}

	void PlantBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Cross(m_Traits.Tiles[0], m_Height);
	}

	PropBlock::PropBlock(std::string id, std::string name, glm::vec3 low, glm::vec3 high) : GroundedBlock(std::move(id), std::move(name)), m_Low(low), m_High(high)
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void PropBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Box(m_Low, m_High, m_Traits.Tiles);
	}

	FluidBlock::FluidBlock(std::string id, std::string name, int lightLoss) : Block(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = m_Traits.Targetable = false;
		m_Traits.HidesItself = m_Traits.Replaceable = m_Traits.Fluid = true;
		m_Traits.LightLoss = std::uint8_t(lightLoss);
		m_Traits.Pass = RenderPass::Translucent;
	}

	void FluidBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Fluid(m_Traits.Tiles[0], 0.875f);
	}
}
