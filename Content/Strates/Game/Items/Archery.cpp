#include "Archery.h"
#include "Facts.h"

#include <Game/Player/Vitals.h>
#include <Game/Render/Sprites.h>

#include "Inventory.h"

namespace Strates
{
	std::vector<Pixel> Arrow::Picture(const TileSet&, int size) const { return Sprites::Draw("arrow", m_Shot.Color, size); }

	bool Bow::Use(UseContext& context) const
	{
		if (!context.Bag || context.Drawn < kLeast) return false;
		for (int slot = 0; slot < context.Bag->Slots(); ++slot)
		{
			const auto* arrow = context.Bag->At(slot).Empty() ? nullptr : dynamic_cast<const Arrow*>(context.Bag->At(slot).What);
			if (!arrow) continue;
			context.Thrown = arrow->What();
			context.Thrown.Harm *= m_Force * context.Bag->Held().Power() * (0.3f + 0.7f * context.Drawn);
			context.Thrown.Speed = 14.0f + 28.0f * context.Drawn;
			context.Pause = 0.12f;
			context.Bag->TakeOne(slot);
			context.Bag->WearOut(context.Bag->Selected());
			return false;   // the bow stays
		}
		context.Told = "No arrows left";
		return false;
	}

	std::vector<Pixel> Bow::Picture(const TileSet&, int size) const { return Sprites::Draw("bow", m_Color, size); }

	bool Staff::Use(UseContext& context) const
	{
		if (!context.Bag || !context.Who) return false;
		if (!context.Who->Spend(m_Warmth)) { context.Told = "Too cold for that"; context.Pause = 0.5f; return false; }
		context.Thrown = m_Shot;
		context.Thrown.Harm *= context.Bag->Held().Power();
		context.Pause = m_Pause;
		context.Bag->WearOut(context.Bag->Selected());
		return false;
	}

	std::vector<Pixel> Staff::Picture(const TileSet&, int size) const { return Sprites::Draw("staff", m_Shot.Color, size); }

	bool Flask::Use(UseContext& context) const
	{
		context.Thrown = m_Shot;
		return true;
	}

	std::vector<Pixel> Flask::Picture(const TileSet&, int size) const { return Sprites::Draw("flask", m_Shot.Color, size); }

	namespace
	{
		// The harm of a shot, and all that comes with it.
		void TellOf(const Shot& shot, float force, Item::Lines& out)
		{
			if (shot.Harm > 0.1f) out.push_back("Hits " + Facts::Number(shot.Harm * force));   // less than that: it is thrown for something else
			if (shot.Pierce > 0) out.push_back("Goes through " + std::to_string(shot.Pierce) + (shot.Pierce > 1 ? " creatures" : " creature"));
			if (shot.Burst > 0.0f) out.push_back("Bursts, " + Facts::Number(shot.Burst) + " blocks around");
			if (shot.Burn > 0.0f) out.push_back("Burns for " + Facts::Number(shot.Burn) + " s");
			if (shot.Chill > 0.0f) out.push_back("Slows for " + Facts::Number(shot.Chill) + " s");
		}
	}

	void Arrow::Tell(const ItemStack& /*stack*/, Lines& out) const { TellOf(m_Shot, 1.0f, out); }
	void Flask::Tell(const ItemStack& /*stack*/, Lines& out) const { TellOf(m_Shot, 1.0f, out); }

	void Bow::Tell(const ItemStack& stack, Lines& out) const
	{
		out.push_back("Arrows hit " + Facts::Number(m_Force * stack.Power()) + " times as hard");
		out.push_back("Drawn in " + Facts::Number(m_DrawTime) + " s");
	}

	void Staff::Tell(const ItemStack& stack, Lines& out) const
	{
		TellOf(m_Shot, stack.Power(), out);
		out.push_back("Costs " + Facts::Number(m_Warmth) + " warmth");
	}
}
