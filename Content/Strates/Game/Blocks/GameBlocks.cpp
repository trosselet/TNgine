#include "GameBlocks.h"

#include "BlockKinds.h"
#include "FluidBlock.h"
#include "SignalBlocks.h"
#include "MachineBlocks.h"
#include "NetworkBlocks.h"

namespace Strates
{
	void RegisterGameBlocks(BlockRegistry& blocks)
	{
		blocks.Add<EmptyBlock>();   // number 0

		// ---- The strata, from the deepest ----
		blocks.Add<SolidBlock>("fondement", "World Floor").Tile("fondement").Hard(-1.0f);
		blocks.Add<SolidBlock>("nuitee", "Deep Stone").Tile("nuitee").Hard(2.6f).Of(Matter::Rock, 1);
		blocks.Add<SolidBlock>("schiste", "Violet Stone").Tile("schiste").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("ocrelle", "Yellow Stone").Tile("ocrelle").Hard(1.3f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("rosepierre", "Pink Stone").Tile("rosepierre").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("bleuargile", "Blue Clay").Tile("bleuargile").Hard(0.8f).Of(Matter::Earth);

		// ---- The surface ----
		blocks.Add<SolidBlock>("terreau", "Dirt").Tile("terreau").Hard(0.5f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("tapis", "Moss").Tiles("tapis_dessus", "tapis_cote", "terreau").Hard(0.6f).Tint().Drops("terreau").Of(Matter::Earth);
		blocks.Add<SolidBlock>("poudrelle", "Coral Sand").Tile("poudrelle").Hard(0.45f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("givrine", "Snow").Tiles("givrine", "givrine_cote", "terreau").Hard(0.5f).Of(Matter::Earth);

		// ---- Veins ----
		blocks.Add<SolidBlock>("braisite", "Coal Vein").Tile("braisite").Hard(2.0f).Glow(3).Of(Matter::Rock, 1).Drops("eclat_braisite", 2);
		blocks.Add<SolidBlock>("verdine", "Jade Vein").Tile("verdine").Hard(2.2f).Of(Matter::Rock, 2).Drops("eclat_verdine");
		blocks.Add<SolidBlock>("ferrane", "Iron Vein").Tile("ferrane").Hard(2.4f).Of(Matter::Rock, 1).Drops("eclat_ferrane", 2);
		blocks.Add<SolidBlock>("luminelle", "Glow Crystal").Tile("luminelle").Hard(1.8f).Glow(12).Of(Matter::Rock, 2).Drops("eclat_luminelle", 3);

		// ---- Plants ----
		blocks.Add<PillarBlock>("lamellier", "Log").Tiles("lamellier_coupe", "lamellier_ecorce", "lamellier_coupe").Hard(1.1f).Of(Matter::Fibre);
		blocks.Add<FoliageBlock>("lamelles", "Leaves").Tile("lamelles").Hard(0.25f).Tint().Of(Matter::Fibre);
		blocks.Add<PillarBlock>("flutier", "Reed Stem").Tiles("flutier_coupe", "flutier_ecorce", "flutier_coupe").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("bulbe", "Glowing Bulb").Tile("bulbe").Hard(0.4f).Glow(13).Of(Matter::Fibre);
		blocks.Add<SeedingPlant>("frisette", "Tall Grass", 0.7f, "thermelle", 0.12f).Tile("frisette").Hard(0.05f).Tint().Drops("");
		blocks.Add<PlantBlock>("clochelume", "Glow Flower", 0.9f).Tile("clochelume").Hard(0.05f).Glow(6);

		// ---- The Upper Fold ----
		blocks.Add<SolidBlock>("nacre", "Sky Stone").Tile("nacre").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("mue", "Sky Moss").Tiles("tapis_dessus", "mue_cote", "nacre").Hard(0.6f).Tint().Of(Matter::Earth);
		blocks.Add<SolidBlock>("aurine", "Gold Vein").Tile("aurine").Hard(2.8f).Glow(4).Of(Matter::Rock, 3).Drops("eclat_aurine", 2);
		blocks.Add<PlantBlock>("plumeau", "Sky Flower", 0.95f).Tile("plumeau").Hard(0.05f).Glow(7);

		// ---- Sown ----
		blocks.Add<CropBlock>("thermelle", "Grain Seeds", "epi_thermelle", false).Tiles("thermelle_jeune", "thermelle_mure", "thermelle_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("perlune", "Night Bean Seeds", "gousse_perlune", true).Tiles("perlune_jeune", "perlune_mure", "perlune_verte").Hard(0.05f).Glow(3).Of(Matter::Fibre);

		// ---- Made by hand ----
		blocks.Add<SolidBlock>("planches", "Planks").Tile("planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("appareil", "Stone Bricks").Tile("appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<StationBlock>("presse", "Crafting Table", Station::Press).Tiles("presse_dessus", "presse_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("foyer", "Furnace", Station::Hearth).Tiles("foyer_dessus", "foyer_cote", "appareil").Hard(1.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<StationBlock>("infusoir", "Brewing Pot", Station::Still).Tiles("infusoir_dessus", "infusoir", "appareil").Hard(1.6f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("trempoir", "Upgrade Stone", Station::Temper).Tiles("trempoir_dessus", "trempoir", "appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<StationBlock>("rangement", "Chest", Station::Shelf).Tiles("planches", "rangement_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("pli", "Portal Stone", Station::Fold).Tiles("pli_dessus", "pli_cote", "pli_cote").Hard(1.6f).Glow(11).Of(Matter::Rock);
		blocks.Add<GlassBlock>("vitrail", "Glass").Tile("vitrail").Hard(0.3f);
		blocks.Add<PropBlock>("lampion", "Lantern", glm::vec3(0.3125f, 0.0f, 0.3125f), glm::vec3(0.6875f, 0.5625f, 0.6875f)).Tile("lampion").Hard(0.15f).Glow(14);

		// ---- Laid thin ----
		blocks.Add<LayerBlock>("couche_schiste", "Violet Stone Layer").Tile("schiste").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_ocrelle", "Yellow Stone Layer").Tile("ocrelle").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_rosepierre", "Pink Stone Layer").Tile("rosepierre").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_appareil", "Brick Layer").Tile("appareil").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_nacre", "Sky Stone Layer").Tile("nacre").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<LayerBlock>("couche_planches", "Plank Layer").Tile("planches").Hard(0.3f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("marqueterie", "Patterned Tiles").Tiles("marqueterie", "marqueterie", "marqueterie").Hard(1.0f).Of(Matter::Rock);

		// ---- The hum ----
		blocks.Add<HumstoneBlock>("chantepierre", "Signal Stone").Tiles("chantepierre_vive", "chantepierre", "chantepierre").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<KnockerBlock>("heurtoir", "Button").Tiles("lueur_verte", "appareil", "appareil").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<TreadBlock>("dalle_sensible", "Pressure Plate").Tile("chantepierre").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<HushBlock>("muette", "Signal Inverter").Tiles("muette_dessus", "muette", "muette").Hard(1.4f).Of(Matter::Rock);
		blocks.Add<TwinBlock>("lampe", "Signal Lamp", "lampe_vive", false).Tile("lampe").Hard(0.5f).Of(Matter::Rock);
		blocks.Add<TwinBlock>("lampe_vive", "Signal Lamp", "lampe", true).Tile("lampe_vive").Hard(0.5f).Glow(15).Of(Matter::Rock).Drops("lampe");
		blocks.Add<TwinBlock>("volet", "Shutter", "volet_ouvert", false).Tile("volet").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<OpenShutter>("volet_ouvert", "Shutter", "volet").Tile("volet").Hard(0.9f).Of(Matter::Fibre).Drops("volet");

		// ---- Machines: they run, and a signal stops them ----
		blocks.Add<ConveyorBlock>("convoyeur", "Conveyor", "convoyeur", "machine").Hard(0.8f).Of(Matter::Rock);
		blocks.Add<SortingConveyor>("trieur", "Sorting Conveyor", "trieur", "machine").Hard(0.8f).Of(Matter::Rock);
		blocks.Add<PullerBlock>("tireur", "Item Puller", "tireur", "machine").Hard(0.9f).Of(Matter::Rock);
		blocks.Add<LiftBlock>("ascenseur", "Lift").Tiles("ascenseur", "machine", "appareil").Hard(1.2f).Glow(6).Of(Matter::Rock);

		// ---- Storage networks ----
		blocks.Add<StorageCore>("noyau", "Storage Core").Tiles("noyau", "noyau", "machine").Hard(1.6f).Glow(10).Of(Matter::Rock);
		blocks.Add<StorageTerminal>("terminal", "Storage Terminal").Tiles("machine", "terminal", "machine").Hard(1.4f).Glow(7).Of(Matter::Rock);
		blocks.Add<StorageCable>("fil", "Storage Cable").Tile("fil").Hard(0.2f).Of(Matter::Rock);

		blocks.Add<CacheBlock>("cache", "Sealed Chest").Tile("cache").Hard(1.0f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("reliquaire", "Guarded Chest", Station::Ward).Tiles("reliquaire_dessus", "reliquaire", "appareil").Hard(-1.0f).Glow(8);
		blocks.Add<OpenReliquary>("reliquaire_ouvert", "Unlocked Chest").Tiles("reliquaire_dessus", "cache", "appareil").Hard(0.8f).Glow(10).Of(Matter::Rock);
		blocks.Add<FluidBlock>("eau", "Water", 2).Tile("eau").Hard(-1.0f);
	}
}
