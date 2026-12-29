#include "Archery.h"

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
}
