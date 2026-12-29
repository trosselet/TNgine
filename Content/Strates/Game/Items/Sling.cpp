#include "Sling.h"
#include "Facts.h"

#include "Inventory.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	using glm::vec3;

	bool Sling::Use(UseContext& context) const
	{
		struct Shard { const char* Key; float Harm; vec3 Color; };
		static const Shard shards[] = {
			{ "eclat_verdine", 8.0f, { 0.30f, 0.86f, 0.62f } }, { "eclat_luminelle", 6.5f, { 0.62f, 0.92f, 1.0f } },
			{ "eclat_ferrane", 5.0f, { 0.80f, 0.70f, 0.64f } }, { "eclat_braisite", 4.0f, { 1.0f, 0.46f, 0.24f } },
		};
		if (!context.Bag) return false;
		for (const Shard& shard : shards)
			for (int slot = context.Bag->Slots(); slot-- > 0;)
			{
				if (context.Bag->At(slot).Empty() || context.Bag->At(slot).What->Key() != shard.Key) continue;
				context.Bag->TakeOne(slot);
				context.Thrown = { shard.Harm * m_Force * context.Bag->Held().Power(), 26.0f, shard.Color };
				context.Bag->WearOut(context.Bag->Selected());
				return false;   // the sling stays
			}
		return false;
	}

	std::vector<Pixel> Sling::Picture(const TileSet&, int size) const { return Sprites::Draw("sling", m_Color, size); }

	void Sling::Tell(const ItemStack& stack, Lines& out) const { out.push_back("Shards hit " + Facts::Number(m_Force * stack.Power()) + " times as hard"); }
}
