#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Base/Types.h>

namespace Strates
{
	// Those of the summits.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Fleece, Skin, Slab, Lamp; };

		// Carries its winter on its back: rolls of fleece, one over the other, on legs that grip the rock.
		// It leaps two blocks high and no fall hurts it, nor whoever rides it.
		class Cragfleece final : public Walker
		{
		public:
			explicit Cragfleece(const Tiles& tiles) : Walker(18.0f, 0.95f, 1.5f), m_Tiles(tiles) { m_Pace = 1.4f; m_Flight = 6.0f; m_Leaps = 2; m_Drops = 6; }
			Drop Leaves(Random& dice) const override { return { "toison", dice.Range(1, 3) }; }
			const char* Craves() const override { return "fleur_cime"; }
			const char* Sheds() const override { return "toison"; }
			float Saddle() const override { return 1.15f; }
			bool SureFooted() const override { return true; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 hide(0.46f, 0.40f, 0.50f), wool(0.94f, 0.90f, 0.84f);
				const float breath = std::sin(m_Age * 1.7f) * 0.012f;
				out.push_back(Part(m_Tiles.Skin, { 0, 0.80f, 0 }, { 0.26f, 0.16f, 0.46f }, hide));
				for (int i = 0; i < 4; ++i)   // the rolls, from the shoulders to the tail
				{
					const float along = 0.36f - 0.25f * float(i), size = i == 1 || i == 2 ? 0.03f : 0.0f;
					out.push_back(Part(m_Tiles.Fleece, { 0, 0.93f + size + breath, along }, { 0.36f + size, 0.24f + size, 0.13f }, wool * (i % 2 ? 0.93f : 1.0f), { 0.12f, 0, 0 }));
				}
				const float nod = std::sin(m_Age * 0.9f) * 0.05f;
				out.push_back(Part(m_Tiles.Skin, { 0, 1.14f, 0.54f }, { 0.11f, 0.22f, 0.11f }, hide * 1.1f, { 0.45f, 0, 0 }));
				out.push_back(Part(m_Tiles.Skin, { 0, 1.32f + nod, 0.74f }, { 0.12f, 0.10f, 0.19f }, hide * 1.25f, { 0.18f + nod, 0, 0 }));
				// No horns: a single plate of slate stands over its brow, like a sail against the wind.
				out.push_back(Part(m_Tiles.Slab, { 0, 1.54f + nod, 0.62f }, { 0.035f, 0.20f, 0.17f }, vec3(0.62f, 0.56f, 0.76f), { -0.45f, 0, 0 }));
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					BodyPart eye = Part(m_Tiles.Lamp, { 0.115f * s, 1.35f + nod, 0.80f }, vec3(0.028f), { 1.0f, 0.84f, 0.46f });
					eye.Glow = 0.5f;
					out.push_back(eye);
					out.push_back(Part(m_Tiles.Fleece, { 0.17f * s, 1.32f + nod, 0.62f }, { 0.07f, 0.03f, 0.05f }, wool * 0.9f, { 0, 0, -0.5f * s }));
					for (int leg = 0; leg < 2; ++leg)
					{
						const float swing = std::sin(Stride() * 3.6f + float(leg) * 3.14f + (side > 0 ? 3.14f : 0.0f));
						const float z = 0.34f - 0.68f * float(leg) + swing * 0.10f, lift = std::max(0.0f, swing) * 0.07f;
						out.push_back(Part(m_Tiles.Skin, { 0.19f * s, 0.40f + lift, z }, { 0.055f, 0.32f, 0.055f }, hide * 0.85f, { -swing * 0.25f, 0, 0 }));
						out.push_back(Part(m_Tiles.Slab, { 0.20f * s, 0.06f + lift, z + 0.03f }, { 0.095f, 0.06f, 0.12f }, vec3(0.56f, 0.50f, 0.66f)));   // hooves like flat stones
					}
				}
			}

		private:
			Tiles m_Tiles;
		};
	}

	void AddHeightKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("toison"), set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		kinds.push_back({ "toison_cime", "Cragfleece", 5, 0.95f, 1.5f, [](const Place& p) { return p.Sky > 0.8f && p.Height >= kHeights; }, [tiles] { return std::make_unique<Cragfleece>(tiles); } });
	}
}
