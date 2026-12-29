#include "GameBlocks.h"
#include "PaintedBlocks.h"
#include "HomeBlocks.h"

#include "DungeonBlocks.h"

#include "BlockKinds.h"
#include "FluidBlock.h"
#include "GrowthBlocks.h"
#include "KilnBlocks.h"
#include "SignalBlocks.h"
#include "MachineBlocks.h"
#include "NetworkBlocks.h"
#include "RailBlock.h"
#include "ShapedBlocks.h"
#include "WetBlocks.h"

#include <Game/Generation/Feature.h>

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
		blocks.Add<SolidBlock>("terreau", "Dirt").Tile("terreau").Strewn().Hard(0.5f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("tapis", "Moss").Tiles("tapis_dessus", "tapis_cote", "terreau").Strewn(false).Hard(0.6f).Tint().Drops("terreau").Of(Matter::Earth);
		blocks.Add<SolidBlock>("poudrelle", "Coral Sand").Tile("poudrelle").Strewn().Hard(0.45f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("givrine", "Snow").Tiles("givrine", "givrine_cote", "terreau").Strewn(false).Hard(0.5f).Of(Matter::Earth);

		blocks.Add<SnowLayer>(SnowLayer::kKey, "Snow Layer").Tile("givrine").Hard(0.08f).Of(Matter::Earth);

		// ---- Veins ----
		const std::vector<std::string> beds = { "schiste", "nuitee", "ocrelle", "rosepierre", "bleuargile" };   // the rocks of the ground
		blocks.Add<OreBlock>("braisite", "Coal Vein", beds).Hard(2.0f).Glow(3).Of(Matter::Rock, 1).Drops("eclat_braisite", 2);
		blocks.Add<OreBlock>("verdine", "Jade Vein", beds).Hard(2.2f).Of(Matter::Rock, 2).Drops("eclat_verdine");
		blocks.Add<OreBlock>("ferrane", "Iron Vein", beds).Hard(2.4f).Of(Matter::Rock, 1).Drops("eclat_ferrane", 2);
		blocks.Add<OreBlock>("luminelle", "Glow Crystal", std::vector<std::string>{ "nuitee", "schiste", "ocrelle", "rosepierre", "bleuargile", "nacre" }).Hard(1.8f).Glow(12).Of(Matter::Rock, 2).Drops("eclat_luminelle", 3);

		// ---- Plants ----
		blocks.Add<PillarBlock>("lamellier", "Log").Tiles("lamellier_coupe", "lamellier_ecorce", "lamellier_coupe").Hard(1.1f).Of(Matter::Fibre);
		blocks.Add<FoliageBlock>("lamelles", "Leaves").Tile("lamelles").Hard(0.25f).Tint().Of(Matter::Fibre).Also("pousse", 0.025f);
		blocks.Add<PillarBlock>("flutier", "Reed Stem").Tiles("flutier_coupe", "flutier_ecorce", "flutier_coupe").Hard(0.8f).Of(Matter::Fibre).Also("pousse_flute", 0.15f);
		blocks.Add<SolidBlock>("bulbe", "Glowing Bulb").Tile("bulbe").Hard(0.4f).Glow(13).Of(Matter::Fibre);
		blocks.Add<SeedingPlant>("frisette", "Tall Grass", 0.7f, "thermelle", 0.12f).Tile("frisette").Hard(0.05f).Tint().Drops("");
		blocks.Add<PlantBlock>("clochelume", "Glow Flower", 0.9f).Tile("clochelume").Hard(0.05f).Glow(6);

		// ---- Young trees: what they become is what stands in the land ----
		blocks.Add<SaplingBlock>("pousse", "Tree Sapling", [](const BlockRegistry& all) { return std::make_unique<LayeredTree>(all, 5, 10); }).Tile("pousse").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<SaplingBlock>("pousse_flute", "Reed Sapling", [](const BlockRegistry& all) { return std::make_unique<LanternReed>(all); }).Tile("pousse_flute").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<SaplingBlock>("pousse_ombelle", "Parasol Sapling", [](const BlockRegistry& all) { return std::make_unique<Parasol>(all); }).Tile("pousse_ombelle").Hard(0.05f).Of(Matter::Fibre);

		// ---- The sea bed ----
		blocks.Add<SeaPlant>("algue", "Kelp", 1.0f, true).Tiles("algue_pointe", "algue", "algue").Hard(0.1f).Of(Matter::Fibre);
		blocks.Add<SeaPlant>("herbe_mer", "Sea Grass", 0.6f, false).Tile("herbe_mer").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<SeaPlant>("algue_lueur", "Lamp Weed", 0.9f, false).Tile("algue_lueur").Hard(0.1f).Glow(10).Of(Matter::Fibre);
		blocks.Add<FishTrapBlock>("nasse", "Fish Trap").Tiles("planches", "osier", "planches").Hard(0.6f).Of(Matter::Fibre);
		blocks.Add<ShellBlock>("coquille", "Pearl Shell").Tiles("perle", "coquille", "coquille").Hard(0.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("corail_rose", "Pink Coral").Tile("corail_rose").Hard(0.8f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("corail_or", "Gold Coral").Tile("corail_or").Hard(0.8f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("corail_bleu", "Blue Coral").Tile("corail_bleu").Hard(0.8f).Glow(5).Of(Matter::Rock);

		// ---- Dungeons ----
		blocks.Add<SolidBlock>("brique_donjon", "Dungeon Brick").Tile("brique_donjon").Hard(7.0f).Of(Matter::Rock, 2);
		blocks.Add<StationBlock>("porte_scellee", "Locked Door", Station::Lock).Tile("porte_scellee").Hard(-1.0f).Glow(4);
		blocks.Add<SpikeBlock>("pointes", "Spike Trap").Tile("pointes").Hard(0.8f).Of(Matter::Rock);
		blocks.Add<NestBlock>("nid", "Monster Nest").Tile("nid").Hard(2.4f).Glow(6).Of(Matter::Rock).Drops("eclat_luminelle", 3);
		blocks.Add<KeyChest>("coffre_cle", "Key Chest").Tile("coffre_cle").Hard(0.8f).Glow(8).Of(Matter::Rock);
		blocks.Add<HoardBlock>("tresor", "Dungeon Chest").Tiles("reliquaire_dessus", "tresor", "appareil").Hard(1.2f).Glow(12).Of(Matter::Rock);

		// ---- The great rooms under the ground ----
		blocks.Add<SolidBlock>("mousse_creux", "Cave Moss").Tiles("mousse_creux", "mousse_creux_cote", "nuitee").Strewn(false).Hard(1.0f).Of(Matter::Rock);
		blocks.Add<PlantBlock>("chapeau", "Glowcap", 0.6f).Tile("chapeau").Hard(0.05f).Glow(11);
		blocks.Add<SolidBlock>("chapeau_pied", "Cap Stem").Tile("chapeau_pied").Hard(0.6f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("grand_chapeau", "Great Cap").Tile("grand_chapeau").Hard(0.4f).Glow(13).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("cristal_creux", "Cave Crystal Block").Tile("cristal_creux").Hard(1.6f).Glow(12).Of(Matter::Rock, 2).Drops("eclat_creux", 2);
		blocks.Add<SolidBlock>("lampe_cristal", "Crystal Lamp").Tile("lampe_cristal").Hard(0.6f).Glow(15).Of(Matter::Rock);

		blocks.Add<SolidBlock>("sable_os", "Bone Dust").Tile("sable_os").Strewn().Hard(0.45f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("os_geant", "Bone Block").Tile("os_geant").Hard(1.4f).Of(Matter::Rock).Drops("os", 2);
		blocks.Add<SolidBlock>("ambre_bloc", "Amber Block").Tile("ambre_bloc").Hard(1.2f).Glow(14).Of(Matter::Rock).Drops("ambre", 2);
		blocks.Add<SolidBlock>("brique_os", "Bone Bricks").Tile("brique_os").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("lampe_ambre", "Amber Lamp").Tile("lampe_ambre").Hard(0.6f).Glow(15).Of(Matter::Rock);

		// ---- The Upper Fold ----
		blocks.Add<SolidBlock>("nacre", "Sky Stone").Tile("nacre").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("mue", "Sky Moss").Tiles("tapis_dessus", "mue_cote", "nacre").Strewn(false).Hard(0.6f).Tint().Of(Matter::Earth);
		blocks.Add<OreBlock>("aurine", "Gold Vein", std::vector<std::string>{ "nacre", "rosepierre" }).Hard(2.8f).Glow(4).Of(Matter::Rock, 3).Drops("eclat_aurine", 2);
		blocks.Add<PlantBlock>("plumeau", "Sky Flower", 0.95f).Tile("plumeau").Hard(0.05f).Glow(7);

		// ---- The Kiln ----
		blocks.Add<SolidBlock>("terre_cuite", "Baked Clay").Tile("terre_cuite").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("emaillee", "Glazed Clay").Tiles("email", "email_cote", "terre_cuite").Hard(1.7f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("suie", "Soot Rock").Tile("suie").Hard(2.0f).Of(Matter::Rock);
		blocks.Add<OreBlock>("cobalt", "Cobalt Vein", std::vector<std::string>{ "terre_cuite", "suie" }).Hard(3.2f).Of(Matter::Rock, 4).Drops("eclat_cobalt", 2);
		blocks.Add<PillarBlock>("cheminee", "Clay Chimney").Tiles("cheminee_coupe", "cheminee", "cheminee_coupe").Hard(1.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("verre_souffle", "Blown Glass").Tile("verre_souffle").Hard(0.7f).Glow(11).Of(Matter::Rock);
		blocks.Add<MoltenBlock>("verre_fondu", "Molten Glass").Tile("verre_fondu").Hard(-1.0f).Glow(14);
		blocks.Add<PlantBlock>("fleur_verre", "Glass Flower", 0.8f).Tile("fleur_verre").Hard(0.05f).Glow(8);
		blocks.Add<JarBlock>("jarre", "Old Jar").Tiles("jarre_dessus", "jarre", "terre_cuite").Hard(0.3f).Of(Matter::Rock);
		blocks.Add<StationBlock>("four", "Kiln Gate", Station::Kiln).Tiles("four_dessus", "four_cote", "four_cote").Hard(1.6f).Glow(12).Of(Matter::Rock);

		// ---- Sown ----
		blocks.Add<CropBlock>("thermelle", "Grain Seeds", "epi_thermelle", false).Tiles("thermelle_jeune", "thermelle_mure", "thermelle_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("perlune", "Night Bean Seeds", "gousse_perlune", true).Tiles("perlune_jeune", "perlune_mure", "perlune_verte").Hard(0.05f).Glow(3).Of(Matter::Fibre);

		// ---- Made by hand ----
		blocks.Add<SolidBlock>("planches", "Planks").Tile("planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("appareil", "Stone Bricks").Tile("appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<StationBlock>("presse", "Crafting Table", Station::Press).Tiles("presse_dessus", "presse_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("foyer", "Furnace", Station::Hearth).Tiles("foyer_dessus", "foyer_cote", "appareil").Hard(1.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<CropBlock>("racine", "Red Root Seeds", "racine_rouge", false).Tiles("racine_jeune", "racine_mure", "racine_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("courge", "Gourd Seeds", "courge_fruit", false).Tiles("courge_jeune", "courge_mure", "courge_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("piment", "Fire Pepper Seeds", "piment_feu", false).Tiles("piment_jeune", "piment_mure", "piment_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<CropBlock>("baie", "Frost Berry Seeds", "baie_givre", false).Tiles("baie_jeune", "baie_mure", "baie_verte").Hard(0.05f).Of(Matter::Fibre);
		blocks.Add<SeedingPlant>("racine_sauvage", "Wild Red Root", 0.7f, "racine", 1.0f).Tile("racine_mure").Hard(0.05f).Drops("racine_rouge");
		blocks.Add<SeedingPlant>("courge_sauvage", "Wild Gourd", 0.7f, "courge", 1.0f).Tile("courge_mure").Hard(0.05f).Drops("courge_fruit");
		blocks.Add<SeedingPlant>("piment_sauvage", "Wild Fire Pepper", 0.7f, "piment", 1.0f).Tile("piment_mure").Hard(0.05f).Drops("piment_feu");
		blocks.Add<SeedingPlant>("baie_sauvage", "Wild Frost Berry", 0.7f, "baie", 1.0f).Tile("baie_mure").Hard(0.05f).Drops("baie_givre");
		blocks.Add<PotBlock>("marmite", "Cooking Pot").Tiles("marmite_dessus", "marmite", "marmite").Hard(1.2f).Glow(6).Of(Matter::Rock);
		blocks.Add<StationBlock>("borne", "Travel Stone", Station::Way).Tiles("borne_dessus", "borne", "appareil").Hard(1.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<StationBlock>("infusoir", "Brewing Pot", Station::Still).Tiles("infusoir_dessus", "infusoir", "appareil").Hard(1.6f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("trempoir", "Upgrade Stone", Station::Temper).Tiles("trempoir_dessus", "trempoir", "appareil").Hard(1.8f).Of(Matter::Rock);
		blocks.Add<BarrelBlock>("tonneau", "Barrel").Faces({ "tonneau_face", "tonneau_cote", "tonneau_bout", "tonneau_bout", "tonneau_cote", "tonneau_cote" }).Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("rangement", "Chest", Station::Shelf).Tiles("planches", "rangement_cote", "planches").Hard(1.2f).Of(Matter::Fibre);
		blocks.Add<StationBlock>("mangeoire", "Trough", Station::Trough).Tiles("mangeoire_dessus", "mangeoire", "planches").Hard(1.0f).Of(Matter::Fibre);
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

		// ---- To build with ----
		const auto stairs = [&](const char* of, const char* name, float hard, Matter matter) { blocks.Add<StairBlock>(std::string("escalier_") + of, std::string(name) + " Stairs").Tile(of).Hard(hard).Of(matter); };
		stairs("planches", "Plank", 0.8f, Matter::Fibre);
		stairs("schiste", "Violet Stone", 1.4f, Matter::Rock);
		stairs("ocrelle", "Yellow Stone", 1.2f, Matter::Rock);
		stairs("rosepierre", "Pink Stone", 1.2f, Matter::Rock);
		stairs("appareil", "Brick", 1.5f, Matter::Rock);
		stairs("nacre", "Sky Stone", 1.5f, Matter::Rock);
		blocks.Add<LinkedBlock>("barriere", "Fence", LinkedBlock::Shape{ 0.125f, 0.0625f, { { 0.3125f, 0.5f }, { 0.6875f, 0.875f } }, true }).Tile("planches").Hard(0.7f).Of(Matter::Fibre);
		blocks.Add<LinkedBlock>("muret", "Brick Wall", LinkedBlock::Shape{ 0.25f, 0.1875f, { { 0.0f, 0.8125f } }, true }).Tile("appareil").Hard(1.5f).Of(Matter::Rock);
		blocks.Add<LinkedBlock>("vitre", "Glass Pane", LinkedBlock::Shape{ 0.0625f, 0.0625f, { { 0.0f, 1.0f } }, false }, RenderPass::Cutout).Tile("vitrail").Hard(0.3f);
		blocks.Add<GateBlock>("portillon", "Gate").Tile("planches").Hard(0.7f).Of(Matter::Fibre);
		blocks.Add<DoorBlock>("porte", "Door").Tiles("porte_haut", "porte_bas", "porte_bas").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<LadderBlock>("echelle", "Ladder").Tile("echelle").Hard(0.3f).Of(Matter::Fibre);
		blocks.Add<BedBlock>("lit", "Bed").Faces({ "planches", "oreiller", "drap", "planches", "drap", "drap" }).Hard(0.6f).Of(Matter::Fibre);
		blocks.Add<FurnitureBlock>("table", "Table", std::vector<CellBox>{ { { 0.0f, 0.8125f, 0.0f }, { 1.0f, 1.0f, 1.0f } }, { { 0.4f, 0.125f, 0.4f }, { 0.6f, 0.8125f, 0.6f } }, { { 0.25f, 0.0f, 0.25f }, { 0.75f, 0.125f, 0.75f } } }).Tile("planches").Hard(0.6f).Of(Matter::Fibre);
		blocks.Add<FurnitureBlock>("chaise", "Chair", std::vector<CellBox>{ { { 0.1875f, 0.4375f, 0.1875f }, { 0.8125f, 0.5625f, 0.8125f } }, { { 0.6875f, 0.5625f, 0.1875f }, { 0.8125f, 1.0f, 0.8125f } },
			{ { 0.1875f, 0.0f, 0.1875f }, { 0.3125f, 0.4375f, 0.3125f } }, { { 0.6875f, 0.0f, 0.1875f }, { 0.8125f, 0.4375f, 0.3125f } }, { { 0.1875f, 0.0f, 0.6875f }, { 0.3125f, 0.4375f, 0.8125f } }, { { 0.6875f, 0.0f, 0.6875f }, { 0.8125f, 0.4375f, 0.8125f } } }).Tile("planches").Hard(0.5f).Of(Matter::Fibre);
		blocks.Add<FurnitureBlock>("panneau", "Sign", std::vector<CellBox>{ { { 0.4375f, 0.4375f, 0.0625f }, { 0.5625f, 1.0f, 0.9375f } }, { { 0.4375f, 0.0f, 0.4375f }, { 0.5625f, 0.4375f, 0.5625f } } }, Station::Note).Tile("panneau").Hard(0.5f).Of(Matter::Fibre);
		blocks.Add<FurnitureBlock>("enseigne", "House Sign", std::vector<CellBox>{ { { 0.4375f, 0.375f, 0.125f }, { 0.5625f, 0.9375f, 0.875f } }, { { 0.4375f, 0.0f, 0.4375f }, { 0.5625f, 0.375f, 0.5625f } } }, Station::Home).Tile("enseigne").Hard(0.5f).Of(Matter::Fibre);
		blocks.Add<DummyBlock>("mannequin", "Training Dummy").Tiles("cible", "paille", "planches").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<GrindstoneBlock>("meule", "Grindstone").Tiles("schiste", "planches", "planches").Hard(1.0f).Of(Matter::Rock);
		blocks.Add<StandBlock>("presentoir", "Display Stand").Tiles("drap", "planches", "planches").Hard(0.7f).Of(Matter::Fibre);
		blocks.Add<ScarecrowBlock>("epouvantail", "Scarecrow").Faces({ "drap", "visage", "paille", "planches", "drap", "drap" }).Hard(0.7f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("ratelier", "Weapon Rack").Tiles("planches", "ratelier", "planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("bibliotheque", "Bookshelf").Tiles("planches", "bibliotheque", "planches").Hard(0.9f).Of(Matter::Fibre);
		blocks.Add<PropBlock>("bougie", "Candle", glm::vec3(0.40625f, 0.0f, 0.40625f), glm::vec3(0.59375f, 0.5f, 0.59375f)).Tiles("bougie_dessus", "bougie", "bougie").Hard(0.05f).Glow(12);
		blocks.Add<Painted<StairBlock>>("enduit", "escalier_enduit", "Plaster Stairs").Hard(0.9f).Of(Matter::Rock);
		blocks.Add<Painted<SlabBlock>>("enduit", "dalle_enduit", "Plaster Slab").Hard(0.7f).Of(Matter::Rock);
		blocks.Add<Painted<RugBlock>>("laine", "carpette", "Rug").Hard(0.2f).Of(Matter::Fibre);
		for (int i = 0; i < Paintable::kColors; ++i)
		{
			const PaintColor& color = kPaintColors[i];
			blocks.Add<Dyed<SolidBlock>>("enduit", i, std::string(color.Name) + " Plaster").Tile(std::string("enduit_") + color.Key).Hard(0.9f).Of(Matter::Rock);
			blocks.Add<Dyed<GlassBlock>>("verre", i, std::string(color.Name) + " Glass", RenderPass::Translucent).Tile(std::string("verre_") + color.Key).Hard(0.3f);
		}

		// ---- The far countries ----
		blocks.Add<SolidBlock>("cendre", "Ash").Tile("cendre").Strewn().Hard(0.4f).Of(Matter::Earth);
		blocks.Add<PillarBlock>("basalte", "Basalt").Tiles("basalte_coupe", "basalte", "basalte_coupe").Hard(1.9f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("etoile", "Fallen Star").Tile("etoile").Hard(1.6f).Glow(14).Of(Matter::Rock).Drops("poussiere_etoile", 2);
		blocks.Add<SolidBlock>("lampe_etoile", "Star Lamp").Tile("lampe_etoile").Hard(0.6f).Glow(15).Of(Matter::Rock);
		blocks.Add<DraftBlock>("brasier", "Ember Rock", 24, false).Tile("brasier").Hard(1.5f).Glow(12).Of(Matter::Rock).Drops("eclat_braisite", 3);
		blocks.Add<SolidBlock>("glace", "Ice").Tile("glace").Hard(0.6f).Of(Matter::Rock);
		blocks.Add<SolidBlock>("sel", "Salt").Tile("sel").Strewn().Hard(0.6f).Of(Matter::Earth);
		blocks.Add<SolidBlock>("cristal_sel", "Salt Crystal").Tile("cristal_sel").Hard(0.8f).Glow(9).Of(Matter::Rock);
		blocks.Add<PillarBlock>("ombelle_pied", "Parasol Stem").Tiles("ombelle_coupe", "ombelle_pied", "ombelle_coupe").Hard(0.8f).Of(Matter::Fibre);
		blocks.Add<SolidBlock>("ombelle", "Parasol Cap").Tiles("ombelle", "ombelle", "ombelle_dessous").Hard(0.4f).Of(Matter::Fibre).Also("pousse_ombelle", 0.025f);
		blocks.Add<PlantBlock>("fleur_cendre", "Cinder Bloom", 0.8f).Tile("fleur_cendre").Hard(0.05f).Glow(6);
		blocks.Add<PlantBlock>("fougere_givre", "Frost Fern", 0.75f).Tile("fougere_givre").Hard(0.05f);
		blocks.Add<PlantBlock>("bouton_spore", "Spore Button", 0.6f).Tile("bouton_spore").Hard(0.05f).Glow(8);

		// ---- On the summits ----
		blocks.Add<PlantBlock>("fleur_cime", "Peak Flower", 0.7f).Tile("fleur_cime").Hard(0.05f);
		blocks.Add<PlantBlock>("touffe_cime", "Mountain Grass", 0.6f).Tile("touffe_cime").Hard(0.05f);
		blocks.Add<FurnitureBlock>("longue_vue", "Lookout Lens", std::vector<CellBox>{ { { 0.3125f, 0.0f, 0.3125f }, { 0.6875f, 0.125f, 0.6875f } }, { { 0.4375f, 0.125f, 0.4375f }, { 0.5625f, 0.625f, 0.5625f } }, { { 0.3125f, 0.625f, 0.0f }, { 0.6875f, 0.9375f, 1.0f } } }, Station::Lookout)
			.Tiles("longue_vue", "longue_vue", "machine").Hard(1.0f).Of(Matter::Rock);

		blocks.Add<FurnitureBlock>("poteau_corde", "Zipline Post", std::vector<CellBox>{ { { 0.25f, 0.0f, 0.25f }, { 0.75f, 0.1875f, 0.75f } }, { { 0.375f, 0.1875f, 0.375f }, { 0.625f, 1.0f, 0.625f } } }, Station::Zipline)
			.Tile("planches").Hard(0.8f).Of(Matter::Fibre);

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
		blocks.Add<HarvesterBlock>("moissonneur", "Harvester").Tiles("moissonneur", "machine", "appareil").Hard(1.0f).Of(Matter::Rock);
		blocks.Add<SprinklerBlock>("arroseur", "Sprinkler").Tiles("arroseur", "machine", "appareil").Hard(1.0f).Of(Matter::Rock);
		blocks.Add<CrafterBlock>("fabricant", "Crafter", "fabricant", "machine").Hard(1.0f).Of(Matter::Rock);
		blocks.Add<LiftBlock>("ascenseur", "Lift").Tiles("ascenseur", "machine", "appareil").Hard(1.2f).Glow(6).Of(Matter::Rock);

		// ---- To go up ----
		blocks.Add<DraftBlock>("souffleur", "Air Vent", 18, true).Tiles("souffleur", "machine", "appareil").Hard(1.0f).Glow(5).Of(Matter::Rock);
		blocks.Add<SpringBlock>("tremplin", "Bounce Pad").Tiles("tremplin", "machine", "planches").Hard(0.8f).Of(Matter::Fibre);

		// ---- Rails: the bar above, the sleepers below ----
		blocks.Add<RailBlock>("rail", "Rail", false).Tiles("rail", "rail", "planches").Hard(0.3f).Of(Matter::Rock);
		blocks.Add<RailBlock>("rail_vif", "Power Rail", true).Tiles("rail_vif", "rail_vif", "planches").Hard(0.3f).Glow(5).Of(Matter::Rock);

		// ---- Storage networks ----
		blocks.Add<StorageCore>("noyau", "Storage Core").Tiles("noyau", "noyau", "machine").Hard(1.6f).Glow(10).Of(Matter::Rock);
		blocks.Add<StorageTerminal>("terminal", "Storage Terminal").Tiles("machine", "terminal", "machine").Hard(1.4f).Glow(7).Of(Matter::Rock);
		blocks.Add<StorageCable>("fil", "Storage Cable").Tile("fil").Hard(0.2f).Of(Matter::Rock);

		blocks.Add<CacheBlock>("cache", "Sealed Chest").Tile("cache").Hard(1.0f).Glow(5).Of(Matter::Rock);
		blocks.Add<StationBlock>("reliquaire", "Guarded Chest", Station::Ward).Tiles("reliquaire_dessus", "reliquaire", "appareil").Hard(-1.0f).Glow(8);
		blocks.Add<OpenReliquary>("reliquaire_ouvert", "Unlocked Chest").Tiles("reliquaire_dessus", "cache", "appareil").Hard(0.8f).Glow(10).Of(Matter::Rock);
		RegisterHomeBlocks(blocks);
		blocks.Add<FluidBlock>("eau", "Water", 1).Tile("eau").Hard(-1.0f);
	}
}
