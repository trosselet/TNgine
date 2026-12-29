#include "Grapple.h"
#include "Facts.h"

#include <algorithm>

#include <Game/Render/Sprites.h>
#include <Game/World/World.h>

#include "Inventory.h"

namespace Strates
{
	using glm::vec3;

	bool Grapple::Use(UseContext& context) const
	{
		// Through grass and the like, to what is solid.
		vec3 from = context.Eye;
		for (float left = m_Reach; left > 0.0f;)
		{
			const BlockHit hit = CastBlockRay(context.Where, from, context.Forward, left);
			if (!hit.Hit) break;
			if (context.Where.TraitsAt(hit.Block).Solid)
			{
				context.Hook = { true, from + context.Forward * hit.Distance, hit.Block, m_Pull };
				if (context.Bag) context.Bag->WearOut(context.Bag->Selected());
				return false;
			}
			from += context.Forward * (hit.Distance + 0.5f);
			left -= hit.Distance + 0.5f;
		}
		context.Told = "Nothing to hook within reach";
		context.Pause = 0.4f;
		return false;
	}

	std::vector<Pixel> Grapple::Picture(const TileSet&, int size) const { return Sprites::Draw("grapple", m_Color, size); }

	void Grapple::Tell(const ItemStack& /*stack*/, Lines& out) const { out.push_back("Bites " + Facts::Number(m_Reach) + " blocks away"); }
}
