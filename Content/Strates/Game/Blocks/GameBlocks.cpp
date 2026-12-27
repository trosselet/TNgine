#include "GameBlocks.h"

#include "BlockKinds.h"

namespace Strates
{
	void RegisterGameBlocks(BlockRegistry& blocks)
	{
		blocks.Add<EmptyBlock>();   // number 0

		// ---- The strata, from the deepest ----
		blocks.Add<SolidBlock>("fondement", "Fondement").Tile("fondement").Hard(-1.0f);
		blocks.Add<SolidBlock>("nuitee", "Roche de nuit").Tile("nuitee").Hard(2.6f).Of(Matter::Rock, 1);
		blocks.Add<SolidBlock>("schiste", "Schiste violet").Tile("schiste").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("ocrelle", "Ocrelle").Tile("ocrelle").Hard(1.3f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("rosepierre", "Rosepierre").Tile("rosepierre").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("bleuargile", "Argile bleue").Tile("bleuargile").Hard(0.8f).Of(Matter::Earth);

		// ---- The surface ----
		blocks.Add<SolidBlock>("terreau", "Terreau prune").Tile("terreau").Hard(0.5f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("tapis", "Tapis de mousse").Tiles("tapis_dessus", "tapis_cote", "terreau").Hard(0.6f).Tint().Drops("terreau").Of(Matter::Earth);
		blocks.Add<SolidBlock>("poudrelle", "Poudrelle corail").Tile("poudrelle").Hard(0.45f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("givrine", "Givrine").Tiles("givrine", "givrine_cote", "terreau").Hard(0.5f).Of(Matter::Earth);

		// ---- Veins ----
		blocks.Add<SolidBlock>("braisite", "Veine de braisite").Tile("braisite").Hard(2.0f).Glow(3).Of(Matter::Rock, 1).Drops("eclat_braisite", 2);
		blocks.Add<SolidBlock>("verdine", "Veine de verdine").Tile("verdine").Hard(2.2f).Of(Matter::Rock, 2).Drops("eclat_verdine");
		blocks.Add<SolidBlock>("ferrane", "Veine de ferrane").Tile("ferrane").Hard(2.4f).Of(Matter::Rock, 1).Drops("eclat_ferrane", 2);
		blocks.Add<SolidBlock>("luminelle", "Luminelle").Tile("luminelle").Hard(1.8f).Glow(12).Of(Matter::Rock, 2).Drops("eclat_luminelle", 3);

		// ---- Plants ----
		blocks.Add<PillarBlock>("lamellier", "Tronc de lamellier").Tiles("lamellier_coupe", "lamellier_ecorce", "lamellier_coupe").Hard(1.1f).Of(Matter::Fibre);
		blocks.Add<FoliageBlock>("lamelles", "Lamelles").Tile("lamelles").Hard(0.25f).Tint().Of(Matter::Fibre);
		blocks.Add<PillarBlock>("flutier", "Tige de flûtier").Tiles("flutier_coupe", "flutier_ecorce", "flutier_coupe").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("bulbe", "Bulbe de flûtier").Tile("bulbe").Hard(0.4f).Glow(13).Of(Matter::Fibre);
		blocks.Add<PlantBlock>("frisette", "Frisette", 0.7f).Tile("frisette").Hard(0.05f).Tint().Drops("");
		blocks.Add<PlantBlock>("clochelume", "Clochelume", 0.9f).Tile("clochelume").Hard(0.05f).Glow(6);

		// ---- Made by hand ----
		blocks.Add<SolidBlock>("planches", "Planches de lamellier").Tile("planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("appareil", "Appareil de schiste").Tile("appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<StationBlock>("presse", "Presse à couches", Station::Press).Tiles("presse_dessus", "presse_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("foyer", "Foyer", Station::Hearth).Tiles("foyer_dessus", "foyer_cote", "appareil").Hard(1.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<GlassBlock>("vitrail", "Vitrail").Tile("vitrail").Hard(0.3f);
		blocks.Add<PropBlock>("lampion", "Lampion", glm::vec3(0.3125f, 0.0f, 0.3125f), glm::vec3(0.6875f, 0.5625f, 0.6875f)).Tile("lampion").Hard(0.15f).Glow(14);

		blocks.Add<FluidBlock>("eau", "Eau", 2).Tile("eau").Hard(-1.0f);
	}
}
