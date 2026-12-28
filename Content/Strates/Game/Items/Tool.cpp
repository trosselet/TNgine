#include "Tool.h"

#include <Game/Player/Vitals.h>
#include <Game/Render/Sprites.h>

namespace Strates
{
	std::vector<Pixel> Tool::Picture(const TileSet&, int size) const { return Sprites::Draw(Drawing(), m_Grade.Color, size); }

	std::vector<Pixel> Blade::Picture(const TileSet&, int size) const { return Sprites::Draw("sword", m_Color, size); }

	bool Food::Use(UseContext& context) const
	{
		constexpr float kEnough = Vitals::kFull - 2.0f;
		if (!context.Who) return false;
		if (context.Who->Warmth() > kEnough && context.Who->Vigour() > kEnough && (m_Breath <= 0.0f || context.Who->Breath() > kEnough)) return false;   // not wasted
		context.Who->Feed(m_Warmth, m_Vigour);
		context.Who->Breathe(m_Breath);
		return true;
	}

	std::vector<Pixel> Material::Picture(const TileSet&, int size) const { return Sprites::DrawFor(Key(), m_Shape == Shape::Rod ? "stick" : m_Shape == Shape::Plate ? "plate" : m_Shape == Shape::Drop ? "drop" : "crystal", m_Color, size); }
}
