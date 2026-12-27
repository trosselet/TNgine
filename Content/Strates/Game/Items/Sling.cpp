#include "Sling.h"

#include <cmath>

#include "Inventory.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Sling::Use(UseContext& context) const
	{
		struct Shard { const char* Key; float Harm; vec3 Color; };
		static const Shard shards[] = {
			{ "eclat_verdine", 8.0f, { 0.30f, 0.86f, 0.62f } }, { "eclat_luminelle", 6.5f, { 0.62f, 0.92f, 1.0f } },
			{ "eclat_ferrane", 5.0f, { 0.80f, 0.70f, 0.64f } }, { "eclat_braisite", 4.0f, { 1.0f, 0.46f, 0.24f } },
		};
		if (!context.Bag) return false;
		for (const Shard& shard : shards)
			for (int slot = Inventory::kSlots; slot-- > 0;)
			{
				if (context.Bag->At(slot).Empty() || context.Bag->At(slot).What->Key() != shard.Key) continue;
				context.Bag->TakeOne(slot);
				context.Thrown = { shard.Harm * m_Force * context.Bag->Held().Power(), 26.0f, shard.Color };
				context.Bag->WearOut(context.Bag->Selected());
				return false;   // the sling stays
			}
		return false;
	}

	std::vector<Pixel> Sling::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A curved haft, and a cord with its cup.
			const vec2 q((p.x + p.y) * 0.7071f, (p.y - p.x) * 0.7071f);
			const float bow = 0.34f - 0.42f * q.y * q.y;
			if (std::abs(q.y) < 0.88f && std::abs(q.x - bow) < 0.10f) return m_Color * (1.05f - 0.3f * std::abs(q.y));
			const float cord = -0.42f + 0.44f * std::abs(q.y);
			if (glm::length((q - vec2(-0.42f, 0.0f)) / vec2(0.17f, 0.24f)) < 1.0f) return vec3(0.55f, 0.36f, 0.42f);
			if (std::abs(q.y) < 0.88f && std::abs(q.x - cord) < 0.045f) return vec3(0.95f, 0.86f, 0.72f);
			return vec3(-1.0f);
		});
	}
}
