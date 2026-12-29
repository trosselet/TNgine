#include "RightTool.h"

#include <Game/Blocks/Block.h>

#include "Rune.h"

namespace Strates::RightTool
{
	namespace
	{
		template<typename Judge>
		int Best(const Inventory& bag, float least, Judge judge)
		{
			int best = -1;
			const auto look = [&](int slot)
			{
				if (bag.At(slot).Empty()) return;
				if (const float worth = judge(bag.At(slot)); worth > least + 0.001f) { least = worth; best = slot; }
			};
			look(bag.Selected());
			for (int slot = 0; slot < bag.Slots(); ++slot) look(slot);
			return best;
		}
	}

	float Worth(const ItemStack& stack, const Block& block)
	{
		if (stack.Empty() || block.Hardness() < 0.0f || !stack.What->Harvests(block)) return 0.0f;
		const float speed = stack.What->BreakingSpeed(block);
		if (speed <= 1.0f) return 1.0f;
		// What digs wide takes more than the block one looks at: only when nothing else does it.
		return stack.What->Wide() > 0 ? 1.01f : speed * stack.Power() * (1.0f + stack.Runes().Dig);
	}

	float Worth(const ItemStack& stack)
	{
		if (stack.Empty()) return 0.0f;
		return stack.What->Strength() * stack.Power() / (stack.What->Rest() * (1.0f - stack.Runes().Haste));
	}

	int For(const Inventory& bag, const Block& block) { return Best(bag, block.Grade() > 0 ? 0.0f : 1.0f, [&](const ItemStack& stack) { return Worth(stack, block); }); }

	int ForFoe(const Inventory& bag)
	{
		static const float hand = 2.0f / 0.45f;   // as Item says of anything that is no weapon
		return Best(bag, hand, [](const ItemStack& stack) { return Worth(stack); });
	}
}
