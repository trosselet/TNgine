#include "Tool.h"
#include "Facts.h"
#include "Rune.h"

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

	void Tool::Tell(const ItemStack& stack, Lines& out) const
	{
		const char* what = m_Matter == Matter::Rock ? "rock" : m_Matter == Matter::Fibre ? "wood" : "earth";
		out.push_back(std::string("Digs ") + what + " " + Facts::Number(m_Grade.Speed * stack.Power() * (1.0f + stack.Runes().Dig)) + " times faster than by hand");
		if (Wide() > 0) out.push_back(std::to_string((2 * Wide() + 1) * (2 * Wide() + 1)) + " blocks at a time");
	}

	void Food::Tell(const ItemStack& /*stack*/, Lines& out) const
	{
		if (m_Warmth > 0.0f) out.push_back("+" + Facts::Number(m_Warmth) + " warmth");
		if (m_Vigour > 0.0f) out.push_back("+" + Facts::Number(m_Vigour) + " vigour");
		if (m_Breath > 0.0f) out.push_back("+" + Facts::Number(m_Breath) + " breath");
	}
}
