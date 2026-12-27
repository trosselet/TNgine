#include "GameBlocks.h"

#include "BlockKinds.h"
#include "FluidBlock.h"
#include "SignalBlocks.h"

namespace Strates
{
	void RegisterGameBlocks(BlockRegistry& blocks)
	{
		blocks.Add<EmptyBlock>();   // number 0

		// ---- The strata, from the deepest ----
		blocks.Add<SolidBlock>("fondement", "Underbed").Tile("fondement").Hard(-1.0f);
		blocks.Add<SolidBlock>("nuitee", "Nightrock").Tile("nuitee").Hard(2.6f).Of(Matter::Rock, 1);
		blocks.Add<SolidBlock>("schiste", "Violet Shale").Tile("schiste").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("ocrelle", "Ochrite").Tile("ocrelle").Hard(1.3f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("rosepierre", "Rosestone").Tile("rosepierre").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("bleuargile", "Blue Marl").Tile("bleuargile").Hard(0.8f).Of(Matter::Earth);

		// ---- The surface ----
		blocks.Add<SolidBlock>("terreau", "Plum Loam").Tile("terreau").Hard(0.5f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("tapis", "Moss Mat").Tiles("tapis_dessus", "tapis_cote", "terreau").Hard(0.6f).Tint().Drops("terreau").Of(Matter::Earth);
		blocks.Add<SolidBlock>("poudrelle", "Coral Dust").Tile("poudrelle").Hard(0.45f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("givrine", "Rime").Tiles("givrine", "givrine_cote", "terreau").Hard(0.5f).Of(Matter::Earth);

		// ---- Veins ----
		blocks.Add<SolidBlock>("braisite", "Cinderite Vein").Tile("braisite").Hard(2.0f).Glow(3).Of(Matter::Rock, 1).Drops("eclat_braisite", 2);
		blocks.Add<SolidBlock>("verdine", "Verdine Vein").Tile("verdine").Hard(2.2f).Of(Matter::Rock, 2).Drops("eclat_verdine");
		blocks.Add<SolidBlock>("ferrane", "Ferrane Vein").Tile("ferrane").Hard(2.4f).Of(Matter::Rock, 1).Drops("eclat_ferrane", 2);
		blocks.Add<SolidBlock>("luminelle", "Luminel").Tile("luminelle").Hard(1.8f).Glow(12).Of(Matter::Rock, 2).Drops("eclat_luminelle", 3);

		// ---- Plants ----
		blocks.Add<PillarBlock>("lamellier", "Slatewood Trunk").Tiles("lamellier_coupe", "lamellier_ecorce", "lamellier_coupe").Hard(1.1f).Of(Matter::Fibre);
		blocks.Add<FoliageBlock>("lamelles", "Slate Leaves").Tile("lamelles").Hard(0.25f).Tint().Of(Matter::Fibre);
		blocks.Add<PillarBlock>("flutier", "Flutereed Stem").Tiles("flutier_coupe", "flutier_ecorce", "flutier_coupe").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("bulbe", "Flutereed Bulb").Tile("bulbe").Hard(0.4f).Glow(13).Of(Matter::Fibre);
		blocks.Add<SeedingPlant>("frisette", "Frizzgrass", 0.7f, "thermelle", 0.12f).Tile("frisette").Hard(0.05f).Tint().Drops("");
		blocks.Add<PlantBlock>("clochelume", "Glowbell", 0.9f).Tile("clochelume").Hard(0.05f).Glow(6);

		// ---- The Upper Fold ----
		blocks.Add<SolidBlock>("nacre", "Pale Nacre").Tile("nacre").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("mue", "Fold Moss").Tiles("tapis_dessus", "mue_cote", "nacre").Hard(0.6f).Tint().Of(Matter::Earth);
		blocks.Add<SolidBlock>("aurine", "Aurine Vein").Tile("aurine").Hard(2.8f).Glow(4).Of(Matter::Rock, 3).Drops("eclat_aurine", 2);
		blocks.Add<PlantBlock>("plumeau", "Veilplume", 0.95f).Tile("plumeau").Hard(0.05f).Glow(7);

		// ---- Sown ----
		blocks.Add<CropBlock>("thermelle", "Thermel", "epi_thermelle", false).Tiles("thermelle_jeune", "thermelle_mure", "thermelle_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("perlune", "Duskpod", "gousse_perlune", true).Tiles("perlune_jeune", "perlune_mure", "perlune_verte").Hard(0.05f).Glow(3).Of(Matter::Fibre);

		// ---- Made by hand ----
		blocks.Add<SolidBlock>("planches", "Slatewood Boards").Tile("planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("appareil", "Coursed Shale").Tile("appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<StationBlock>("presse", "Layer Press", Station::Press).Tiles("presse_dessus", "presse_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("foyer", "Hearth", Station::Hearth).Tiles("foyer_dessus", "foyer_cote", "appareil").Hard(1.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<StationBlock>("infusoir", "Steeping Urn", Station::Still).Tiles("infusoir_dessus", "infusoir", "appareil").Hard(1.6f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("rangement", "Shelf Stack", Station::Shelf).Tiles("planches", "rangement_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("pli", "Fold Stone", Station::Fold).Tiles("pli_dessus", "pli_cote", "pli_cote").Hard(1.6f).Glow(11).Of(Matter::Rock);
		blocks.Add<GlassBlock>("vitrail", "Leaded Glass").Tile("vitrail").Hard(0.3f);
		blocks.Add<PropBlock>("lampion", "Paper Lamp", glm::vec3(0.3125f, 0.0f, 0.3125f), glm::vec3(0.6875f, 0.5625f, 0.6875f)).Tile("lampion").Hard(0.15f).Glow(14);

		// ---- Laid thin ----
		blocks.Add<LayerBlock>("couche_schiste", "Shale Layer").Tile("schiste").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_ocrelle", "Ochrite Layer").Tile("ocrelle").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_rosepierre", "Rosestone Layer").Tile("rosepierre").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_appareil", "Coursed Layer").Tile("appareil").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_nacre", "Nacre Layer").Tile("nacre").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_planches", "Board Layer").Tile("planches").Hard(0.3f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("marqueterie", "Bedwork Inlay").Tiles("marqueterie", "marqueterie", "marqueterie").Hard(1.0f).Of(Matter::Rock);

		// ---- The hum ----
		blocks.Add<HumstoneBlock>("chantepierre", "Humshale").Tiles("chantepierre_vive", "chantepierre", "chantepierre").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<KnockerBlock>("heurtoir", "Knocker").Tiles("lueur_verte", "appareil", "appareil").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<TreadBlock>("dalle_sensible", "Tread Slate").Tile("chantepierre").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<HushBlock>("muette", "Hush Stone").Tiles("muette_dessus", "muette", "muette").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<TwinBlock>("lampe", "Hum Lamp", "lampe_vive", false).Tile("lampe").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<TwinBlock>("lampe_vive", "Hum Lamp", "lampe", true).Tile("lampe_vive").Hard(0.5f).Glow(15).Of(Matter::Rock).Drops("lampe");
		blocks.Add<TwinBlock>("volet", "Shutter", "volet_ouvert", false).Tile("volet").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<OpenShutter>("volet_ouvert", "Shutter", "volet").Tile("volet").Hard(0.9f).Of(Matter::Fibre).Drops("volet");

		blocks.Add<CacheBlock>("cache", "Sealed Cache").Tile("cache").Hard(1.0f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("reliquaire", "Warded Reliquary", Station::Ward).Tiles("reliquaire_dessus", "reliquaire", "appareil").Hard(-1.0f).Glow(8);
		blocks.Add<OpenReliquary>("reliquaire_ouvert", "Reliquary").Tiles("reliquaire_dessus", "cache", "appareil").Hard(0.8f).Glow(10).Of(Matter::Rock);
		blocks.Add<FluidBlock>("eau", "Water", 2).Tile("eau").Hard(-1.0f);
	}
}
