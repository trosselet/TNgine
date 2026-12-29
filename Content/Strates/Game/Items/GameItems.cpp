#include "GameItems.h"
#include "Brush.h"
#include "BuildingWand.h"
#include "Buckler.h"

#include <Game/Blocks/GameBlocks.h>

#include "Brew.h"
#include "Implements.h"
#include "Mantle.h"
#include "Archery.h"
#include "Arms.h"
#include "Grapple.h"
#include "Company.h"
#include "Backpack.h"
#include "Wing.h"
#include "Rune.h"
#include "Sling.h"
#include "Tool.h"
#include "Armour.h"
#include "Trinket.h"

namespace Strates
{
	namespace
	{
		struct Head { const char* Key; const char* Name; ToolGrade Grade; const char* Material; };

		// The materials of the tools, from the first.
		const Head kHeads[] = {
			{ "ocrelle", "Stone", { 1, 2.6f, 70, { 0.90f, 0.68f, 0.40f } }, "ocrelle" },
			{ "ferrane", "Iron", { 2, 4.2f, 240, { 0.80f, 0.72f, 0.70f } }, "plaque_ferrane" },
			{ "verdine", "Jade", { 3, 6.5f, 700, { 0.34f, 0.80f, 0.60f } }, "plaque_verdine" },
			{ "coeur", "Heart Stone", { 4, 9.0f, 1800, { 1.0f, 0.55f, 0.36f } }, "coeur_strate" },
			{ "ardent", "Ember", { 5, 12.0f, 2800, { 1.0f, 0.40f, 0.18f } }, "noyau_ardent" },
			{ "cobalt", "Cobalt", { 5, 13.5f, 3600, { 0.30f, 0.48f, 0.98f } }, "plaque_cobalt" },
			{ "etoile", "Star", { 6, 15.0f, 4200, { 0.70f, 0.82f, 1.0f } }, "eclat_couronne" },
		};

		// Before all of them, made by hand from the first trunk: it takes what a hand takes, quicker.
		const ToolGrade kWooden{ 0, 1.7f, 40, { 0.78f, 0.56f, 0.38f } };
	}

	void RegisterGameItems(ItemRegistry& items)
	{
		items.Add<Material>("hampe", "Stick", Material::Shape::Rod, glm::vec3(0.80f, 0.60f, 0.50f));
		items.Add<Material>("eclat_braisite", "Coal", Material::Shape::Shard, glm::vec3(0.92f, 0.42f, 0.24f));
		items.Add<Material>("eclat_ferrane", "Raw Iron", Material::Shape::Shard, glm::vec3(0.72f, 0.62f, 0.57f));
		items.Add<Material>("eclat_verdine", "Raw Jade", Material::Shape::Shard, glm::vec3(0.30f, 0.76f, 0.56f));
		items.Add<Material>("eclat_luminelle", "Glow Shard", Material::Shape::Shard, glm::vec3(0.60f, 0.88f, 1.00f));
		items.Add<Material>("plaque_ferrane", "Iron Plate", Material::Shape::Plate, glm::vec3(0.80f, 0.72f, 0.70f));
		items.Add<Material>("plaque_verdine", "Jade Plate", Material::Shape::Plate, glm::vec3(0.36f, 0.82f, 0.62f));
		items.Add<Material>("coeur_strate", "Heart Stone", Material::Shape::Plate, glm::vec3(1.0f, 0.52f, 0.34f));
		items.Add<Material>("echo", "Echo Stone", Material::Shape::Drop, glm::vec3(0.60f, 0.58f, 0.86f));
		items.Add<Sling>("fronde", "Sling", 1.0f, 180, glm::vec3(0.80f, 0.60f, 0.50f));
		items.Add<Sling>("fronde_coeur", "Heart Stone Sling", 1.8f, 900, glm::vec3(1.0f, 0.55f, 0.36f));
		items.Add<Buckler>("bouclier_bois", "Wooden Shield", 0.50f, 60, glm::vec3(0.80f, 0.58f, 0.46f), glm::vec3(0.52f, 0.38f, 0.44f));
		items.Add<Buckler>("bouclier_ferrane", "Iron Shield", 0.65f, 160, glm::vec3(0.62f, 0.56f, 0.64f), glm::vec3(0.90f, 0.82f, 0.78f));
		items.Add<Buckler>("bouclier_verdine", "Jade Shield", 0.75f, 340, glm::vec3(0.28f, 0.66f, 0.52f), glm::vec3(0.78f, 0.94f, 0.80f));
		items.Add<Buckler>("bouclier_cobalt", "Cobalt Shield", 0.85f, 800, glm::vec3(0.24f, 0.38f, 0.86f), glm::vec3(1.0f, 0.70f, 0.42f));
		constexpr unsigned arm = unsigned(Gear::Arm), tool = unsigned(Gear::Tool), shield = unsigned(Gear::Shield);
		items.Add<Rune>("rune_feu", "Fire Rune", "your blows set on fire", arm, RunePower{ .Burn = 3.0f }, glm::vec3(1.0f, 0.50f, 0.24f));
		items.Add<Rune>("rune_gel", "Frost Rune", "your blows numb", arm, RunePower{ .Chill = 2.0f }, glm::vec3(0.62f, 0.88f, 1.0f));
		items.Add<Rune>("rune_avide", "Leech Rune", "your blows heal you a little", arm, RunePower{ .Leech = 0.08f }, glm::vec3(0.92f, 0.32f, 0.50f));
		items.Add<Rune>("rune_vive", "Swift Rune", "you strike sooner again", arm, RunePower{ .Haste = 0.20f }, glm::vec3(1.0f, 0.88f, 0.42f));
		items.Add<Rune>("rune_creuse", "Digging Rune", "it digs faster", tool, RunePower{ .Dig = 0.40f }, glm::vec3(0.88f, 0.68f, 0.44f));
		items.Add<Rune>("rune_trouvaille", "Fortune Rune", "veins often give twice as much", tool, RunePower{ .Finds = 0.25f }, glm::vec3(0.46f, 0.92f, 0.62f));
		items.Add<Rune>("rune_durable", "Lasting Rune", "it lasts much longer", arm | tool | shield, RunePower{ .Lasts = 0.75f }, glm::vec3(0.78f, 0.76f, 0.86f));
		items.Add<Rune>("rune_epine", "Thorn Rune", "it gives back half of what it meets", shield, RunePower{ .Thorns = 0.5f }, glm::vec3(0.60f, 0.80f, 0.34f));
		items.Add<Rune>("rune_parade", "Parry Rune", "it leaves you more time to parry", shield, RunePower{ .Parry = 0.13f }, glm::vec3(0.70f, 0.56f, 1.0f));
		items.Add<Bell>("cloche", "Deep Bell", "morterrain");
		items.Add<Mantle>("manteau_feuillet", "Light Coat", 0.25f, 0.12f, glm::vec3(0.80f, 0.56f, 0.54f), glm::vec3(0.95f, 0.82f, 0.66f));
		items.Add<Mantle>("manteau_ferrane", "Iron Coat", 0.30f, 0.32f, glm::vec3(0.62f, 0.56f, 0.60f), glm::vec3(0.88f, 0.80f, 0.76f));
		items.Add<Mantle>("manteau_coeur", "Heart Stone Coat", 0.60f, 0.48f, glm::vec3(0.44f, 0.28f, 0.44f), glm::vec3(1.0f, 0.56f, 0.32f));
		items.Add<Material>("eclat_aurine", "Raw Gold", Material::Shape::Shard, glm::vec3(1.0f, 0.84f, 0.42f));
		items.Add<Material>("plaque_aurine", "Gold Plate", Material::Shape::Plate, glm::vec3(1.0f, 0.86f, 0.50f));
		items.Add<Material>("plume", "Skimmer Feather", Material::Shape::Shard, glm::vec3(0.86f, 0.78f, 1.0f));
		items.Add<Mantle>("manteau_plume", "Feather Coat", 0.45f, 0.38f, glm::vec3(0.78f, 0.70f, 0.96f), glm::vec3(1.0f, 0.88f, 0.58f), true);
		items.Add<Material>("soie_pli", "Fold Silk", Material::Shape::Plate, glm::vec3(0.98f, 0.66f, 0.78f));
		items.Add<Mantle>("manteau_pli", "Silk Coat", 0.70f, 0.55f, glm::vec3(0.92f, 0.56f, 0.70f), glm::vec3(0.84f, 0.80f, 1.0f), true);
		items.Add<Bell>("cloche_haute", "High Bell", "long_pli");

		// ---- From the water ----
		items.Add<DriftLine>("ligne", "Fishing Line");
		items.Add<Food>("raie_schiste", "Flat Fish", Material::Shape::Plate, glm::vec3(0.56f, 0.52f, 0.72f), 10.0f, 2.0f);
		items.Add<Food>("corallin", "Coral Fish", Material::Shape::Shard, glm::vec3(1.0f, 0.56f, 0.46f), 12.0f, 2.0f);
		items.Add<Food>("givrelle", "Ice Fish", Material::Shape::Shard, glm::vec3(0.72f, 0.88f, 1.0f), 4.0f, 8.0f);
		items.Add<Material>("anguille", "Glowing Eel", Material::Shape::Rod, glm::vec3(0.56f, 0.96f, 0.80f));
		items.Add<Material>("aveugline", "Cave Fish", Material::Shape::Drop, glm::vec3(0.94f, 0.86f, 0.90f));
		items.Add<Material>("voilefin", "Sky Fish", Material::Shape::Plate, glm::vec3(0.92f, 0.76f, 1.0f));
		items.Add<Food>("filet_grille", "Cooked Fish", Material::Shape::Plate, glm::vec3(0.90f, 0.60f, 0.42f), 45.0f, 14.0f);

		// ---- Brews ----
		items.Add<Material>("fiole", "Empty Bottle", Material::Shape::Drop, glm::vec3(0.80f, 0.90f, 0.96f));
		items.Add<Brew>("breuvage_foulee", "Speed Potion", "quicker on your feet", Boons{ .Pace = 0.35f }, 120.0f, glm::vec3(1.0f, 0.78f, 0.36f));
		items.Add<Brew>("breuvage_plume", "Lightness Potion", "one more jump, and soft falls", Boons{ .Leaps = 1, .Glides = true, .Ballast = 1.0f }, 90.0f, glm::vec3(0.84f, 0.74f, 1.0f));
		items.Add<Brew>("breuvage_pierre", "Shield Potion", "the cold and the blows hurt less", Boons{ .Insulation = 0.85f, .Warding = 0.30f }, 180.0f, glm::vec3(0.96f, 0.50f, 0.34f));
		items.Add<Brew>("breuvage_abime", "Diver Potion", "no need to breathe, and quicker digging", Boons{ .Dig = 0.40f, .Lungs = 1.0f }, 150.0f, glm::vec3(0.36f, 0.70f, 0.90f));
		items.Add<Brew>("breuvage_baume", "Healing Potion", "vigour comes back", Boons{ .Mends = 4.5f }, 12.0f, glm::vec3(0.96f, 0.50f, 0.66f));
		items.Add<Brew>("breuvage_ardeur", "Strength Potion", "strikes half as hard again", Boons{ .Force = 0.50f }, 75.0f, glm::vec3(0.92f, 0.30f, 0.30f));

		// ---- From the Undersong ----
		items.Add<Bell>("cloche_aveugle", "Blind Bell", "sous_chant");
		items.Add<Material>("voix_creuse", "Hollow Voice", Material::Shape::Drop, glm::vec3(0.46f, 0.76f, 0.88f));
		items.Add<Horn>("corne", "Undersong Horn", 9.0f, 7.0f);
		items.Add<Mantle>("manteau_creux", "Hollow Coat", 0.60f, 0.62f, glm::vec3(0.30f, 0.36f, 0.60f), glm::vec3(0.56f, 0.90f, 0.94f));
		items.Add<Material>("sel_trempe", "Upgrade Salt", Material::Shape::Shard, glm::vec3(1.0f, 0.90f, 0.72f));

		// ---- From the far countries ----
		items.Add<Material>("ecaille_braise", "Ember Scale", Material::Shape::Shard, glm::vec3(0.96f, 0.46f, 0.26f));
		items.Add<Material>("fourrure_givre", "Frost Fur", Material::Shape::Plate, glm::vec3(0.84f, 0.92f, 1.0f));
		items.Add<Material>("corde", "Rope", Material::Shape::Plate, glm::vec3(0.86f, 0.70f, 0.48f));
		items.Add<Material>("toison", "Fleece", Material::Shape::Plate, glm::vec3(0.96f, 0.91f, 0.82f));
		items.Add<Mantle>("manteau_toison", "Fleece Coat", 0.68f, 0.24f, glm::vec3(0.92f, 0.86f, 0.76f), glm::vec3(0.58f, 0.50f, 0.68f));
		items.Add<Material>("eclat_sel", "Pure Salt", Material::Shape::Shard, glm::vec3(1.0f, 0.88f, 0.92f));
		items.Add<Food>("spore_douce", "Sweet Spore", Material::Shape::Drop, glm::vec3(0.52f, 0.92f, 0.78f), 18.0f, 6.0f);
		items.Add<Food>("soupe_spore", "Spore Soup", Material::Shape::Drop, glm::vec3(0.42f, 0.70f, 0.78f), 75.0f, 25.0f);
		items.Add<Food>("poisson_sale", "Salted Fish", Material::Shape::Plate, glm::vec3(0.96f, 0.74f, 0.66f), 50.0f, 35.0f);
		items.Add<Mantle>("manteau_fourrure", "Fur Coat", 0.78f, 0.18f, glm::vec3(0.72f, 0.82f, 0.94f), glm::vec3(1.0f, 0.98f, 0.96f));
		items.Add<Bell>("cloche_ardente", "Ember Bell", "inextinguible");
		items.Add<Material>("noyau_ardent", "Ember Core", Material::Shape::Drop, glm::vec3(1.0f, 0.46f, 0.18f));
		items.Add<Sling>("fronde_ardente", "Ember Sling", 2.6f, 1500, glm::vec3(1.0f, 0.42f, 0.20f));
		items.Add<Mantle>("manteau_ardent", "Ember Coat", 0.85f, 0.66f, glm::vec3(0.30f, 0.24f, 0.34f), glm::vec3(1.0f, 0.46f, 0.18f));

		// ---- To go further ----
		items.Add<Carriage>("bateau", "Boat", false);
		items.Add<Carriage>("wagonnet", "Cart", true);

		// ---- To strike from afar ----
		const auto arrow = [&](const char* key, const char* name, float harm, glm::vec3 color, float burst, float burn, float chill)
		{
			Shot shot{ .Harm = harm, .Color = color, .As = Shot::Look::Arrow, .Weight = 12.0f, .Burst = burst, .Burn = burn, .Chill = chill };
			if (burst <= 0.0f) shot.Leaves = key;
			items.Add<Arrow>(key, name, shot);
		};
		arrow("fleche", "Arrow", 10.0f, glm::vec3(0.80f, 0.74f, 0.76f), 0.0f, 0.0f, 0.0f);
		arrow("fleche_ardente", "Fire Arrow", 10.0f, glm::vec3(1.0f, 0.46f, 0.20f), 0.0f, 5.0f, 0.0f);
		arrow("fleche_givre", "Frost Arrow", 9.0f, glm::vec3(0.62f, 0.90f, 1.0f), 0.0f, 0.0f, 5.0f);
		arrow("fleche_eclat", "Blast Arrow", 11.0f, glm::vec3(1.0f, 0.70f, 0.80f), 2.8f, 0.0f, 0.0f);
		items.Add<Material>("poussiere_etoile", "Star Dust", Material::Shape::Shard, glm::vec3(0.80f, 0.90f, 1.0f));
		items.Add<Arrow>("fleche_etoile", "Star Arrow", Shot{ .Harm = 16.0f, .Color = { 0.82f, 0.92f, 1.0f }, .As = Shot::Look::Arrow, .Weight = 0.0f, .Pierce = 1, .Leaves = "fleche_etoile" });
		items.Add<Trinket>("charme_etoile", "Star Charm", "vigour comes back, shots hit harder", Boons{ .Mends = 0.6f, .Aim = 0.15f }, Trinket::Shape::Bead, glm::vec3(0.82f, 0.90f, 1.0f));
		items.Add<Bow>("arc_bois", "Wooden Bow", 1.1f, 0.85f, 220, glm::vec3(0.86f, 0.62f, 0.46f));
		items.Add<Bow>("arc_verdine", "Jade Bow", 1.9f, 0.80f, 800, glm::vec3(0.36f, 0.84f, 0.62f));
		items.Add<Bow>("arc_pli", "Silk Bow", 2.9f, 0.60f, 1600, glm::vec3(0.96f, 0.62f, 0.78f));
		items.Add<Staff>("baton_ardent", "Ember Staff", Shot{ .Harm = 26.0f, .Speed = 22.0f, .Color = { 1.0f, 0.50f, 0.20f }, .As = Shot::Look::Orb, .Weight = 4.0f, .Burst = 2.6f, .Burn = 4.0f }, 7.0f, 0.70f, 700);
		items.Add<Staff>("baton_creux", "Hollow Staff", Shot{ .Harm = 21.0f, .Speed = 34.0f, .Color = { 0.50f, 0.86f, 0.98f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Pierce = 4 }, 4.0f, 0.45f, 900);
		items.Add<Flask>("flacon_souffle", "Blast Flask", Shot{ .Harm = 30.0f, .Speed = 15.0f, .Color = { 1.0f, 0.62f, 0.40f }, .As = Shot::Look::Flask, .Weight = 16.0f, .Burst = 3.2f, .Digs = 2 });

		// ---- Trinkets: only found, in reliquaries ----
		items.Add<Bell>("cloche_etoile", "Star Bell", "couronne");
		items.Add<Material>("eclat_couronne", "Crown Shard", Material::Shape::Shard, glm::vec3(0.66f, 0.76f, 1.0f));
		items.Add<Bow>("arc_couronne", "Crown Bow", 4.2f, 0.50f, 3200, glm::vec3(0.62f, 0.76f, 1.0f));
		items.Add<Staff>("baton_couronne", "Crown Staff", Shot{ .Harm = 38.0f, .Speed = 30.0f, .Color = { 1.0f, 0.88f, 0.55f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Pierce = 2, .Burst = 0.0f, .Size = 1.6f }, 6.0f, 0.50f, 1600);
		items.Add<Backpack>("sac_dos", "Small Backpack", 8, glm::vec3(0.80f, 0.58f, 0.40f));
		items.Add<Backpack>("grand_sac", "Large Backpack", 16, glm::vec3(0.58f, 0.42f, 0.66f));
		items.Add<Wing>("aile_feuille", "Leaf Wing", "hold the jump in the air to fly", 1.6f, 2.4f, glm::vec3(0.52f, 0.78f, 0.60f));
		items.Add<Wing>("aile_pli", "Silk Wing", "hold the jump in the air to fly; dive to go faster", 3.5f, 1.0f, glm::vec3(0.98f, 0.62f, 0.74f));
		items.Add<Wing>("aile_couronne", "Crown Wing", "flies further and faster than any other", 6.0f, 0.6f, glm::vec3(0.66f, 0.76f, 1.0f));
		items.Add<Grapple>("grappin", "Grappling Hook", 20.0f, 13.0f, 180, glm::vec3(0.80f, 0.72f, 0.70f));
		items.Add<Grapple>("grappin_verdine", "Jade Grappling Hook", 32.0f, 19.0f, 600, glm::vec3(0.36f, 0.82f, 0.62f));
		items.Add<Trinket>("perle_rebond", "Jump Bead", "jump once more in the air", Boons{ .Leaps = 1 }, Trinket::Shape::Bead, glm::vec3(0.56f, 0.86f, 0.98f));
		items.Add<Trinket>("crampon", "Climbing Hook", "hold the jump against a wall to climb", Boons{ .Climbs = true }, Trinket::Shape::Fang, glm::vec3(0.72f, 0.66f, 0.84f));
		items.Add<Trinket>("ruban", "Dash Ribbon", "Ctrl in the air darts forward", Boons{ .Slips = true, .Pace = 0.05f }, Trinket::Shape::Ring, glm::vec3(0.98f, 0.56f, 0.70f));
		items.Add<Trinket>("longue_main", "Long Hand", "reaches two blocks further", Boons{ .Reach = 2.0f }, Trinket::Shape::Fang, glm::vec3(0.94f, 0.78f, 0.56f));
		items.Add<Trinket>("bague_foreuse", "Digging Ring", "digs a third faster", Boons{ .Dig = 0.35f }, Trinket::Shape::Ring, glm::vec3(0.90f, 0.66f, 0.30f));
		items.Add<Trinket>("croc_strate", "Strength Fang", "strikes a quarter harder", Boons{ .Force = 0.25f }, Trinket::Shape::Fang, glm::vec3(0.96f, 0.46f, 0.38f));
		items.Add<Trinket>("braise_cousue", "Warm Ember", "keeps a good part of the warmth in", Boons{ .Insulation = 0.4f }, Trinket::Shape::Bead, glm::vec3(1.0f, 0.56f, 0.28f));
		items.Add<Trinket>("poumon_nacre", "Breath Shell", "one breath lasts three times longer", Boons{ .Lungs = 0.67f }, Trinket::Shape::Bead, glm::vec3(0.90f, 0.86f, 1.0f));
		items.Add<Trinket>("lest_plume", "Soft Landing Ring", "falls hurt far less", Boons{ .Ballast = 0.8f }, Trinket::Shape::Ring, glm::vec3(0.70f, 0.90f, 0.78f));

		// ---- For the friends ----
		items.Add<Whistle>("sifflet", "Whistle");
		items.Add<Collar>("collier_ferrane", "Iron Collar", 1, glm::vec3(0.72f, 0.70f, 0.82f));
		items.Add<Collar>("collier_verdine", "Jade Collar", 2, glm::vec3(0.36f, 0.84f, 0.62f));
		items.Add<Collar>("collier_aurine", "Gold Collar", 3, glm::vec3(1.0f, 0.78f, 0.36f));

		items.Add<Bell>("tambour", "Raid Drum", "raid");
		items.Add<Trinket>("medaille_hameau", "Hamlet Medal", "strikes harder, blows hurt less, vigour comes back", Boons{ .Warding = 0.08f, .Mends = 0.25f, .Blows = 0.08f }, Trinket::Shape::Ring, glm::vec3(1.0f, 0.80f, 0.44f));

		// ---- What the rare creatures leave (Creatures/Elite) ----
		items.Add<Material>("noyau_elite", "Elite Core", Material::Shape::Drop, glm::vec3(1.0f, 0.80f, 0.46f));
		items.Add<Trinket>("relique_vif", "Swift Band", "quicker, and digs a little faster", Boons{ .Dig = 0.08f, .Pace = 0.12f }, Trinket::Shape::Ring, glm::vec3(1.0f, 0.92f, 0.40f));
		items.Add<Trinket>("relique_rage", "Raging Fang", "strikes harder, much more so when badly hurt", Boons{ .Blows = 0.12f, .Fury = 0.30f }, Trinket::Shape::Fang, glm::vec3(1.0f, 0.36f, 0.26f));
		items.Add<Trinket>("relique_geant", "Giant Bead", "blows hurt less, vigour comes back", Boons{ .Warding = 0.12f, .Mends = 0.35f }, Trinket::Shape::Bead, glm::vec3(0.80f, 0.62f, 0.44f));
		items.Add<Trinket>("relique_gele", "Frozen Ring", "the cold and the blows hurt less", Boons{ .Insulation = 0.30f, .Warding = 0.08f }, Trinket::Shape::Ring, glm::vec3(0.56f, 0.86f, 1.0f));
		items.Add<Trinket>("relique_avide", "Draining Fang", "each creature that falls heals you", Boons{ .Blows = 0.05f, .Spoils = 9.0f }, Trinket::Shape::Fang, glm::vec3(0.80f, 0.40f, 0.86f));
		items.Add<Trinket>("relique_double", "Splitting Bead", "shots hit harder and go through one more", Boons{ .Aim = 0.12f, .Pierce = 1 }, Trinket::Shape::Bead, glm::vec3(0.50f, 0.94f, 0.60f));

		// ---- Armour: three pieces of a matter, worth more together ----
		const auto suit = [&](const std::string& matter, const std::string& name, const char* told, const Boons& piece, const Boons& whole, glm::vec3 color, glm::vec3 edge)
		{
			const auto set = std::make_shared<const ArmourSet>(ArmourSet{ name, told, whole, color, edge });
			items.Add<Armour>("casque_" + matter, name + " Helmet", Armour::Part::Head, piece, set);
			items.Add<Armour>("jambieres_" + matter, name + " Leggings", Armour::Part::Legs, piece, set);
			items.Add<Armour>("bottes_" + matter, name + " Boots", Armour::Part::Feet, piece, set);
		};
		suit("ferrane", "Iron", "blows hurt less", Boons{ .Warding = 0.05f }, Boons{ .Warding = 0.10f }, glm::vec3(0.66f, 0.60f, 0.62f), glm::vec3(0.90f, 0.82f, 0.78f));
		suit("fourrure", "Fur", "warm, and quicker on your feet", Boons{ .Insulation = 0.05f, .Warding = 0.03f }, Boons{ .Pace = 0.08f, .Insulation = 0.15f }, glm::vec3(0.66f, 0.76f, 0.90f), glm::vec3(1.0f, 0.98f, 0.96f));
		suit("verdine", "Jade", "digs faster", Boons{ .Dig = 0.03f, .Warding = 0.07f }, Boons{ .Dig = 0.15f, .Warding = 0.05f }, glm::vec3(0.30f, 0.70f, 0.54f), glm::vec3(0.72f, 0.96f, 0.78f));
		suit("creux", "Hollow", "each creature that falls heals you", Boons{ .Warding = 0.08f }, Boons{ .Warding = 0.05f, .Spoils = 6.0f }, glm::vec3(0.28f, 0.34f, 0.58f), glm::vec3(0.56f, 0.90f, 0.94f));
		suit("ardent", "Ember", "strikes harder", Boons{ .Insulation = 0.04f, .Warding = 0.09f }, Boons{ .Force = 0.15f }, glm::vec3(0.32f, 0.25f, 0.34f), glm::vec3(1.0f, 0.48f, 0.20f));
		suit("pli", "Silk", "one more jump in the air", Boons{ .Pace = 0.02f, .Warding = 0.08f }, Boons{ .Leaps = 1, .Ballast = 0.4f }, glm::vec3(0.88f, 0.52f, 0.68f), glm::vec3(0.86f, 0.82f, 1.0f));

		suit("cobalt", "Cobalt", "molten glass does not burn you", Boons{ .Warding = 0.09f }, Boons{ .Fireproof = true, .Warding = 0.05f }, glm::vec3(0.24f, 0.38f, 0.86f), glm::vec3(1.0f, 0.66f, 0.40f));

		// ---- From the Kiln ----
		items.Add<Material>("eclat_cobalt", "Raw Cobalt", Material::Shape::Shard, glm::vec3(0.30f, 0.48f, 0.98f));
		items.Add<Material>("plaque_cobalt", "Cobalt Plate", Material::Shape::Plate, glm::vec3(0.36f, 0.54f, 1.0f));
		items.Add<Brush>("pinceau", "Paint Brush");
		items.Add<SleepingBag>("couchage", "Sleeping Bag");
		items.Add<BuildingWand>("baguette", "Building Wand", 9, glm::vec3(0.80f, 0.72f, 0.70f));
		items.Add<BuildingWand>("grande_baguette", "Great Building Wand", 25, glm::vec3(0.36f, 0.82f, 0.62f));
		items.Add<Bell>("cloche_four", "Kiln Bell", "cru");
		items.Add<Material>("coeur_four", "Kiln Heart", Material::Shape::Drop, glm::vec3(1.0f, 0.60f, 0.30f));
		items.Add<Blade>("lame_four", "Molten Sword", 24.0f, 4600, glm::vec3(1.0f, 0.62f, 0.26f), 0.6f);
		items.Add<Staff>("baton_four", "Glass Staff", Shot{ .Harm = 34.0f, .Speed = 24.0f, .Color = { 1.0f, 0.70f, 0.32f }, .As = Shot::Look::Orb, .Weight = 5.0f, .Burst = 3.0f, .Burn = 5.0f }, 7.0f, 0.60f, 1500);
		items.Add<Trinket>("anneau_four", "Kiln Ring", "molten glass does not burn you, strikes harder", Boons{ .Force = 0.12f, .Fireproof = true }, Trinket::Shape::Ring, glm::vec3(1.0f, 0.60f, 0.30f));
		items.Add<Brew>("breuvage_four", "Fireproof Potion", "molten glass does not burn you", Boons{ .Fireproof = true }, 120.0f, glm::vec3(1.0f, 0.66f, 0.28f));

		// ---- From the field to the pot ----
		items.Add<Food>("racine_rouge", "Red Root", Material::Shape::Rod, glm::vec3(0.90f, 0.32f, 0.38f), 10.0f, 6.0f);
		items.Add<Food>("courge_fruit", "Gourd", Material::Shape::Drop, glm::vec3(0.96f, 0.76f, 0.32f), 14.0f, 4.0f);
		items.Add<Food>("piment_feu", "Fire Pepper", Material::Shape::Shard, glm::vec3(1.0f, 0.38f, 0.20f), 30.0f, 0.0f);
		items.Add<Food>("baie_givre", "Frost Berry", Material::Shape::Drop, glm::vec3(0.40f, 0.52f, 1.0f), 2.0f, 10.0f);
		items.Add<Meal>("ragout", "Root Stew", "vigour comes back little by little", Boons{ .Warding = 0.08f, .Mends = 0.5f }, 240.0f, 70.0f, 30.0f, glm::vec3(0.80f, 0.34f, 0.30f));
		items.Add<Meal>("soupe_courge", "Gourd Soup", "the cold hurts less", Boons{ .Insulation = 0.55f }, 300.0f, 95.0f, 20.0f, glm::vec3(0.98f, 0.70f, 0.28f));
		items.Add<Meal>("brochette", "Fire Skewer", "strikes harder", Boons{ .Force = 0.20f }, 240.0f, 80.0f, 15.0f, glm::vec3(0.96f, 0.36f, 0.20f));
		items.Add<Meal>("tarte_baies", "Berry Pie", "quicker on your feet", Boons{ .Pace = 0.15f }, 300.0f, 45.0f, 40.0f, glm::vec3(0.44f, 0.46f, 0.94f));
		items.Add<Meal>("tourte", "Miner Pie", "digs a quarter faster", Boons{ .Dig = 0.25f }, 300.0f, 65.0f, 25.0f, glm::vec3(0.72f, 0.56f, 0.40f));
		items.Add<Meal>("festin", "Great Feast", "a little better at everything", Boons{ .Dig = 0.20f, .Force = 0.15f, .Pace = 0.12f, .Insulation = 0.30f, .Warding = 0.10f, .Mends = 0.4f }, 480.0f, 100.0f, 80.0f, glm::vec3(0.92f, 0.62f, 0.36f));

		// ---- Dungeons ----
		items.Add<Material>("cle_donjon", "Dungeon Key", Material::Shape::Rod, glm::vec3(1.0f, 0.80f, 0.40f));
		items.Add<Blade>("lame_gardien", "Warden Sword", 18.0f, 3200, glm::vec3(0.50f, 0.90f, 0.86f), 0.8f);
		items.Add<Trinket>("oeil_donjon", "Dungeon Eye", "strikes harder by hand and from afar", Boons{ .Blows = 0.18f, .Aim = 0.18f }, Trinket::Shape::Bead, glm::vec3(1.0f, 0.44f, 0.54f));
		items.Add<Trinket>("cape_ombre", "Shadow Clasp", "quicker, and each creature that falls heals a little", Boons{ .Pace = 0.10f, .Spoils = 6.0f }, Trinket::Shape::Ring, glm::vec3(0.46f, 0.38f, 0.62f));

		// ---- Under the ground ----
		items.Add<Material>("eclat_creux", "Cave Crystal", Material::Shape::Shard, glm::vec3(0.56f, 0.80f, 1.0f));
		items.Add<Food>("chapeau_grille", "Grilled Cap", Material::Shape::Plate, glm::vec3(0.62f, 0.86f, 0.78f), 30.0f, 16.0f);
		items.Add<Trinket>("lentille", "Miner Lens", "digs faster, and finds twice as much more often", Boons{ .Dig = 0.20f, .Finds = 0.20f }, Trinket::Shape::Ring, glm::vec3(0.56f, 0.80f, 1.0f));
		items.Add<Staff>("baton_cristal", "Crystal Staff", Shot{ .Harm = 13.0f, .Speed = 38.0f, .Color = { 0.62f, 0.76f, 1.0f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Pierce = 1, .Size = 0.7f }, 2.0f, 0.22f, 900);

		items.Add<Material>("os", "Bone", Material::Shape::Rod, glm::vec3(0.94f, 0.89f, 0.78f));
		items.Add<Material>("ambre", "Amber", Material::Shape::Drop, glm::vec3(1.0f, 0.64f, 0.22f));
		items.Add<Trinket>("charme_ambre", "Amber Charm", "vigour comes back, and it keeps you warm", Boons{ .Insulation = 0.30f, .Mends = 0.40f }, Trinket::Shape::Bead, glm::vec3(1.0f, 0.64f, 0.22f));

		items.Add<Bell>("cloche_creuse", "Crystal Bell", "vieille_geode");
		items.Add<Material>("noyau_geode", "Geode Core", Material::Shape::Drop, glm::vec3(0.70f, 0.66f, 1.0f));
		items.Add<Hammer>("marteau_geode", "Geode Hammer", ToolGrade{ 4, 7.0f, 6000, { 0.62f, 0.70f, 1.0f } });
		items.Add<Trinket>("coque_geode", "Geode Shell", "takes a fifth of every blow", Boons{ .Warding = 0.20f }, Trinket::Shape::Bead, glm::vec3(0.62f, 0.54f, 0.86f));

		// ---- The sea ----
		items.Add<Material>("perle", "Pearl", Material::Shape::Drop, glm::vec3(0.94f, 0.92f, 1.0f));
		items.Add<Material>("nageoire", "Fin", Material::Shape::Plate, glm::vec3(0.98f, 0.66f, 0.48f));
		items.Add<Material>("dent_mer", "Hook Tooth", Material::Shape::Shard, glm::vec3(0.96f, 0.92f, 0.82f));
		items.Add<Food>("rouleau_algue", "Kelp Roll", Material::Shape::Plate, glm::vec3(0.42f, 0.66f, 0.44f), 55.0f, 25.0f, 40.0f);
		items.Add<Trinket>("palmes", "Flippers", "swims almost twice as fast", Boons{ .Swims = 0.8f }, Trinket::Shape::Fang, glm::vec3(0.98f, 0.66f, 0.48f));
		items.Add<Trinket>("masque", "Diving Mask", "sees far under water, one breath lasts twice as long", Boons{ .Lungs = 0.5f, .Clear = true }, Trinket::Shape::Ring, glm::vec3(0.46f, 0.80f, 0.90f));
		items.Add<Trinket>("collier_perles", "Pearl String", "finds twice as much a little more often", Boons{ .Finds = 0.15f }, Trinket::Shape::Ring, glm::vec3(0.94f, 0.92f, 1.0f));
		items.Add<Staff>("baton_maree", "Tide Staff", Shot{ .Harm = 18.0f, .Speed = 26.0f, .Color = { 0.44f, 0.80f, 0.96f }, .As = Shot::Look::Orb, .Weight = 2.0f, .Pierce = 2, .Chill = 3.0f }, 3.0f, 0.40f, 800);

		items.Add<Material>("terminal_poche", "Pocket Terminal", Material::Shape::Plate, glm::vec3(0.73f, 0.61f, 1.0f));
		items.Add<Needle>("aiguille", "Fold Needle");
		items.Add<Fertilizer>("engrais", "Fertilizer");
		items.Add<Jug>("cruche", "Clay Jug", "cruche_pleine", false);
		items.Add<Jug>("cruche_pleine", "Water Jug", "cruche", true);
		items.Add<Food>("feuillet", "Soft Flake", Material::Shape::Plate, glm::vec3(0.90f, 0.62f, 0.56f), 8.0f, 0.0f);
		items.Add<Food>("nectar", "Nectar", Material::Shape::Drop, glm::vec3(1.0f, 0.66f, 0.28f), 16.0f, 2.0f);
		items.Add<Food>("feuillete", "Cooked Flake", Material::Shape::Plate, glm::vec3(0.93f, 0.68f, 0.34f), 40.0f, 8.0f);
		items.Add<Food>("infusion", "Flower Tea", Material::Shape::Drop, glm::vec3(0.52f, 0.62f, 0.95f), 45.0f, 30.0f);
		items.Add<Material>("epi_thermelle", "Grain", Material::Shape::Shard, glm::vec3(0.98f, 0.62f, 0.34f));
		items.Add<Food>("galette", "Flat Bread", Material::Shape::Plate, glm::vec3(0.96f, 0.56f, 0.38f), 60.0f, 20.0f);
		items.Add<Food>("gousse_perlune", "Night Bean", Material::Shape::Drop, glm::vec3(0.72f, 0.66f, 0.96f), 4.0f, 0.0f, 70.0f);   // air for divers
		items.Add<Burin>("burin_bois", "Wooden Pickaxe", kWooden);
		items.Add<Serpe>("serpe_bois", "Wooden Axe", kWooden);
		items.Add<Racloir>("racloir_bois", "Wooden Shovel", kWooden);
		items.Add<Blade>("lame_bois", "Wooden Sword", 5.0f, kWooden.Lifetime, kWooden.Color);
		for (const Head& head : kHeads)
		{
			const std::string key = head.Key, name = head.Name;
			items.Add<Burin>("burin_" + key, name + " Pickaxe", head.Grade);
			items.Add<Serpe>("serpe_" + key, name + " Axe", head.Grade);
			items.Add<Racloir>("racloir_" + key, name + " Shovel", head.Grade);
			items.Add<Blade>("lame_" + key, name + " Sword", 5.0f + 2.5f * float(head.Grade.Grade), head.Grade.Lifetime, head.Grade.Color);
			const float strength = 5.0f + 2.5f * float(head.Grade.Grade);   // of a sword; as much a second for each, more or less
			items.Add<Spear>("lance_" + key, name + " Spear", strength * 1.1f, head.Grade);
			items.Add<Dagger>("dague_" + key, name + " Dagger", strength * 0.45f, head.Grade);
			items.Add<Maul>("masse_" + key, name + " Maul", strength * 1.75f, head.Grade);
		}
	}

	const std::vector<const char*>& GameRunes()
	{
		static const std::vector<const char*> keys = { "rune_feu", "rune_gel", "rune_avide", "rune_vive", "rune_creuse", "rune_trouvaille", "rune_durable", "rune_epine", "rune_parade" };
		return keys;
	}

	void RegisterGameRecipes(RecipeBook& book)
	{
		// ---- By hand ----
		book.Add(Station::Hand, "planches", 3, { { "lamellier", 1 } });
		book.Add(Station::Hand, "hampe", 3, { { "planches", 1 } });
		book.Add(Station::Hand, "hampe", 2, { { "flutier", 1 } });
		book.Add(Station::Hand, "presse", 1, { { "planches", 4 }, { "schiste", 2 }, { "planches", 1 } });

		book.Add(Station::Hand, "burin_bois", 1, { { "hampe", 2 }, { "planches", 3 } });
		book.Add(Station::Hand, "serpe_bois", 1, { { "hampe", 1 }, { "planches", 2 }, { "hampe", 1 } });
		book.Add(Station::Hand, "racloir_bois", 1, { { "hampe", 2 }, { "planches", 1 } });
		book.Add(Station::Hand, "lame_bois", 1, { { "hampe", 1 }, { "planches", 2 } });

		// ---- At the press ----
		for (const Head& head : kHeads)
		{
			const std::string key = head.Key;
			book.Add(Station::Press, "burin_" + key, 1, { { "hampe", 2 }, { head.Material, 3 } });
			book.Add(Station::Press, "serpe_" + key, 1, { { "hampe", 1 }, { head.Material, 2 }, { "hampe", 1 } });
			book.Add(Station::Press, "lame_" + key, 1, { { "hampe", 1 }, { head.Material, 4 } });
			book.Add(Station::Press, "lance_" + key, 1, { { "hampe", 3 }, { head.Material, 3 } });
			book.Add(Station::Press, "dague_" + key, 1, { { "hampe", 1 }, { head.Material, 2 } });
			book.Add(Station::Press, "masse_" + key, 1, { { "hampe", 2 }, { head.Material, 6 } });
			book.Add(Station::Press, "racloir_" + key, 1, { { "hampe", 2 }, { head.Material, 1 }, { "lamelles", 2 } });
		}
		const auto rune = [&](const char* key, const char* with, int count) { book.Add(Station::Press, key, 1, { { "appareil", 1 }, { "eclat_creux", 2 }, { with, count } }); };
		rune("rune_feu", "ecaille_braise", 2);
		rune("rune_gel", "fourrure_givre", 2);
		rune("rune_avide", "aveugline", 2);
		rune("rune_vive", "plume", 2);
		rune("rune_creuse", "plaque_verdine", 2);
		rune("rune_trouvaille", "perle", 1);
		rune("rune_durable", "plaque_ferrane", 5);
		rune("rune_epine", "dent_mer", 1);
		rune("rune_parade", "plaque_aurine", 1);
		book.Add(Station::Press, "bouclier_bois", 1, { { "planches", 5 }, { "hampe", 2 }, { "planches", 1 } });
		book.Add(Station::Press, "bouclier_ferrane", 1, { { "bouclier_bois", 1 }, { "plaque_ferrane", 4 } });
		book.Add(Station::Press, "bouclier_verdine", 1, { { "bouclier_ferrane", 1 }, { "plaque_verdine", 3 } });
		book.Add(Station::Press, "bouclier_cobalt", 1, { { "bouclier_verdine", 1 }, { "plaque_cobalt", 3 } });
		book.Add(Station::Hand, "manteau_feuillet", 1, { { "lamelles", 4 }, { "feuillet", 6 } });
		book.Add(Station::Press, "manteau_ferrane", 1, { { "manteau_feuillet", 1 }, { "plaque_ferrane", 5 } });
		book.Add(Station::Press, "manteau_coeur", 1, { { "manteau_ferrane", 1 }, { "plaque_verdine", 2 }, { "coeur_strate", 4 } });
		book.Add(Station::Press, "manteau_plume", 1, { { "manteau_ferrane", 1 }, { "plaque_aurine", 2 }, { "plume", 6 } });
		book.Add(Station::Press, "pli", 1, { { "appareil", 2 }, { "echo", 1 }, { "eclat_luminelle", 4 }, { "appareil", 2 } });
		book.Add(Station::Press, "four", 1, { { "appareil", 2 }, { "noyau_ardent", 1 }, { "plaque_aurine", 2 }, { "appareil", 2 } });
		book.Add(Station::Press, "cloche_four", 1, { { "plaque_cobalt", 2 }, { "echo", 1 }, { "fleur_verre", 4 } });
		book.Add(Station::Press, "lame_four", 1, { { "lame_cobalt", 1 }, { "coeur_four", 4 } });
		book.Add(Station::Press, "baton_four", 1, { { "baton_ardent", 1 }, { "coeur_four", 3 }, { "plaque_cobalt", 2 } });
		book.Add(Station::Press, "anneau_four", 1, { { "coeur_four", 3 }, { "plaque_aurine", 2 } });
		book.Add(Station::Hearth, "plaque_cobalt", 1, { { "eclat_braisite", 2 }, { "eclat_cobalt", 3 } });
		book.Add(Station::Still, "breuvage_four", 2, { { "fiole", 2 }, { "fleur_verre", 2 }, { "eclat_braisite", 1 } });
		book.Add(Station::Press, "cloche_haute", 1, { { "plaque_aurine", 2 }, { "echo", 1 }, { "plume", 4 } });
		book.Add(Station::Press, "manteau_pli", 1, { { "manteau_plume", 1 }, { "soie_pli", 4 } });
		book.Add(Station::Press, "aiguille", 1, { { "plaque_aurine", 1 }, { "soie_pli", 3 }, { "hampe", 1 } });
		book.Add(Station::Press, "chantepierre", 8, { { "schiste", 4 }, { "eclat_luminelle", 1 }, { "schiste", 4 } });
		book.Add(Station::Press, "heurtoir", 2, { { "schiste", 1 }, { "hampe", 1 }, { "eclat_verdine", 1 } });
		book.Add(Station::Press, "dalle_sensible", 2, { { "chantepierre", 1 }, { "lamelles", 2 } });
		book.Add(Station::Press, "muette", 2, { { "chantepierre", 1 }, { "eclat_braisite", 1 }, { "chantepierre", 1 } });
		book.Add(Station::Press, "lampe", 2, { { "chantepierre", 1 }, { "eclat_luminelle", 2 }, { "vitrail", 1 } });
		book.Add(Station::Press, "volet", 4, { { "planches", 3 }, { "chantepierre", 1 }, { "planches", 3 } });
		book.Add(Station::Press, "fronde", 1, { { "hampe", 2 }, { "feuillet", 1 }, { "hampe", 1 } });
		book.Add(Station::Press, "fronde_coeur", 1, { { "fronde", 1 }, { "coeur_strate", 2 } });
		book.Add(Station::Press, "cloche", 1, { { "plaque_ferrane", 2 }, { "echo", 1 }, { "eclat_luminelle", 3 } });
		book.Add(Station::Press, "rangement", 1, { { "planches", 3 }, { "hampe", 2 }, { "planches", 3 } });
		book.Add(Station::Press, "tonneau", 1, { { "planches", 4 }, { "plaque_ferrane", 1 }, { "planches", 4 } });
		book.Add(Station::Press, "foyer", 1, { { "bleuargile", 2 }, { "schiste", 6 }, { "bleuargile", 2 } });
		book.Add(Station::Press, "appareil", 4, { { "schiste", 2 }, { "poudrelle", 1 }, { "schiste", 2 } });
		book.Add(Station::Press, "lampion", 2, { { "hampe", 1 }, { "bulbe", 1 }, { "lamelles", 1 } });
		book.Add(Station::Press, "lampion", 3, { { "hampe", 1 }, { "eclat_luminelle", 1 }, { "lamelles", 1 } });

		for (const char* stone : { "schiste", "ocrelle", "rosepierre", "appareil", "nacre", "planches" }) book.Add(Station::Press, std::string("couche_") + stone, 8, { { stone, 2 } });
		for (const char* stone : { "schiste", "ocrelle", "rosepierre", "appareil", "nacre", "planches" }) book.Add(Station::Press, std::string("escalier_") + stone, 4, { { stone, 3 } });
		book.Add(Station::Press, "barriere", 4, { { "hampe", 2 }, { "planches", 2 } });
		book.Add(Station::Press, "portillon", 1, { { "hampe", 4 }, { "planches", 1 } });
		book.Add(Station::Press, "muret", 4, { { "appareil", 3 } });
		book.Add(Station::Press, "vitre", 8, { { "vitrail", 3 } });
		book.Add(Station::Press, "porte", 1, { { "planches", 4 }, { "eclat_ferrane", 1 } });
		book.Add(Station::Press, "echelle", 4, { { "hampe", 5 } });
		book.Add(Station::Press, "lit", 1, { { "planches", 3 }, { "lamelles", 6 } });
		book.Add(Station::Press, "table", 1, { { "hampe", 2 }, { "planches", 2 } });
		book.Add(Station::Press, "chaise", 1, { { "hampe", 2 }, { "planches", 1 } });
		book.Add(Station::Press, "ratelier", 1, { { "planches", 4 }, { "hampe", 2 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "couchage", 1, { { "feuillet", 6 }, { "lamelles", 6 } });
		book.Add(Station::Press, "enseigne", 1, { { "hampe", 1 }, { "planches", 3 }, { "feuillet", 1 } });
		book.Add(Station::Press, "panneau", 2, { { "hampe", 1 }, { "planches", 2 } });
		book.Add(Station::Press, "bibliotheque", 1, { { "planches", 4 }, { "lamelles", 3 } });
		book.Add(Station::Press, "bougie", 3, { { "nectar", 1 }, { "hampe", 1 } });
		book.Add(Station::Press, "escalier_enduit", 4, { { "enduit_blanc", 3 } });
		book.Add(Station::Press, "dalle_enduit", 4, { { "enduit_blanc", 2 } });
		book.Add(Station::Press, "trappe", 2, { { "planches", 3 }, { "hampe", 1 } });
		book.Add(Station::Press, "chaine", 6, { { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "lustre", 1, { { "chaine", 1 }, { "bulbe", 1 } });
		book.Add(Station::Press, "lustre", 2, { { "chaine", 2 }, { "eclat_luminelle", 1 } });
		book.Add(Station::Press, "rideau", 4, { { "hampe", 1 }, { "feuillet", 2 } });
		book.Add(Station::Press, "etagere", 2, { { "planches", 3 }, { "feuillet", 1 } });
		book.Add(Station::Press, "poutre", 4, { { "lamellier", 2 } });
		for (const char* plant : { "clochelume", "plumeau", "fougere_givre", "fleur_cendre", "bouton_spore", "fleur_cime" }) book.Add(Station::Press, std::string("pot_") + plant, 1, { { "bleuargile", 1 }, { plant, 1 } });
		book.Add(Station::Press, "carpette", 4, { { "feuillet", 2 }, { "lamelles", 1 } });
		book.Add(Station::Press, "baguette", 1, { { "plaque_ferrane", 3 }, { "hampe", 2 } });
		book.Add(Station::Press, "grande_baguette", 1, { { "plaque_verdine", 4 }, { "baguette", 1 } });
		book.Add(Station::Press, "pinceau", 1, { { "hampe", 1 }, { "feuillet", 1 }, { "clochelume", 2 } });
		for (const PaintColor& color : kPaintColors)
		{
			book.Add(Station::Press, std::string("enduit_") + color.Key, 8, { { "poudrelle", 4 }, { "bleuargile", 4 }, { color.Pigment, 1 } });
			book.Add(Station::Press, std::string("verre_") + color.Key, 4, { { "vitrail", 4 }, { color.Pigment, 1 } });
		}
		book.Add(Station::Press, "tambour", 1, { { "planches", 4 }, { "lamelles", 4 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "borne", 1, { { "appareil", 4 }, { "echo", 1 }, { "plaque_ferrane", 2 }, { "eclat_luminelle", 4 } });
		book.Add(Station::Press, "trempoir", 1, { { "plaque_ferrane", 3 }, { "bleuargile", 2 }, { "appareil", 4 } });
		book.Add(Station::Press, "convoyeur", 8, { { "planches", 3 }, { "plaque_ferrane", 1 }, { "eclat_luminelle", 1 } });
		book.Add(Station::Press, "trieur", 2, { { "convoyeur", 2 }, { "eclat_verdine", 1 } });
		book.Add(Station::Press, "tireur", 1, { { "appareil", 2 }, { "plaque_ferrane", 1 }, { "chantepierre", 1 } });
		book.Add(Station::Press, "ascenseur", 1, { { "appareil", 4 }, { "plaque_verdine", 1 }, { "eclat_luminelle", 4 } });
		book.Add(Station::Press, "fil", 6, { { "vitrail", 2 }, { "plaque_ferrane", 1 }, { "eclat_luminelle", 1 }, { "vitrail", 2 } });
		book.Add(Station::Press, "terminal", 1, { { "plaque_ferrane", 3 }, { "plaque_verdine", 1 }, { "eclat_luminelle", 4 }, { "vitrail", 2 } });
		book.Add(Station::Press, "noyau", 1, { { "appareil", 4 }, { "plaque_verdine", 3 }, { "echo", 1 }, { "eclat_luminelle", 6 } });
		book.Add(Station::Press, "terminal_poche", 1, { { "plaque_aurine", 2 }, { "echo", 1 }, { "terminal", 1 } });
		book.Add(Station::Press, "ligne", 1, { { "hampe", 3 }, { "lamelles", 3 }, { "eclat_ferrane", 1 } });
		book.Add(Station::Press, "infusoir", 1, { { "bleuargile", 4 }, { "plaque_ferrane", 1 }, { "appareil", 4 } });
		book.Add(Station::Press, "cloche_aveugle", 1, { { "plaque_verdine", 2 }, { "echo", 1 }, { "aveugline", 3 } });
		book.Add(Station::Press, "corne", 1, { { "voix_creuse", 3 }, { "plaque_ferrane", 2 } });
		book.Add(Station::Press, "manteau_creux", 1, { { "manteau_ferrane", 1 }, { "voix_creuse", 4 } });

		book.Add(Station::Hand, "engrais", 3, { { "os", 2 } });
		book.Add(Station::Hand, "engrais", 1, { { "terreau", 1 }, { "lamelles", 6 } });
		book.Add(Station::Press, "arroseur", 1, { { "appareil", 3 }, { "plaque_ferrane", 2 }, { "vitrail", 1 } });
		book.Add(Station::Press, "moissonneur", 1, { { "appareil", 3 }, { "plaque_ferrane", 2 }, { "eclat_verdine", 2 } });
		book.Add(Station::Press, "fabricant", 1, { { "appareil", 3 }, { "presse", 1 }, { "plaque_ferrane", 2 }, { "plaque_verdine", 1 } });
		book.Add(Station::Press, "manteau_toison", 1, { { "manteau_feuillet", 1 }, { "toison", 5 } });
		book.Add(Station::Press, "carpette", 8, { { "toison", 1 } });
		book.Add(Station::Hand, "corde", 2, { { "lamelles", 6 }, { "hampe", 1 } });
		book.Add(Station::Press, "mannequin", 1, { { "planches", 2 }, { "hampe", 3 }, { "lamelles", 6 } });
		book.Add(Station::Press, "nasse", 1, { { "hampe", 6 }, { "planches", 2 }, { "lamelles", 4 } });
		book.Add(Station::Press, "meule", 1, { { "planches", 3 }, { "schiste", 4 }, { "hampe", 2 } });
		book.Add(Station::Press, "presentoir", 1, { { "planches", 3 }, { "feuillet", 2 } });
		book.Add(Station::Press, "epouvantail", 1, { { "hampe", 4 }, { "lamelles", 8 }, { "feuillet", 4 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "poteau_corde", 2, { { "planches", 6 }, { "hampe", 2 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "longue_vue", 1, { { "vitrail", 2 }, { "plaque_aurine", 1 }, { "plaque_ferrane", 2 } });
		book.Add(Station::Press, "manteau_fourrure", 1, { { "manteau_feuillet", 1 }, { "fourrure_givre", 6 } });
		book.Add(Station::Press, "cloche_ardente", 1, { { "plaque_ferrane", 1 }, { "echo", 1 }, { "ecaille_braise", 4 } });
		book.Add(Station::Press, "fronde_ardente", 1, { { "fronde_coeur", 1 }, { "noyau_ardent", 2 } });
		book.Add(Station::Press, "manteau_ardent", 1, { { "manteau_ferrane", 1 }, { "ecaille_braise", 4 }, { "noyau_ardent", 4 } });
		book.Add(Station::Press, "poisson_sale", 2, { { "filet_grille", 2 }, { "eclat_sel", 1 } });
		book.Add(Station::Hearth, "soupe_spore", 2, { { "eclat_braisite", 1 }, { "spore_douce", 2 }, { "bouton_spore", 1 } });
		book.Add(Station::Hearth, "sel_trempe", 1, { { "eclat_braisite", 1 }, { "eclat_luminelle", 1 }, { "eclat_sel", 3 } });

		book.Add(Station::Press, "bateau", 1, { { "planches", 5 }, { "hampe", 2 } });
		book.Add(Station::Press, "wagonnet", 1, { { "plaque_ferrane", 4 }, { "planches", 1 } });
		book.Add(Station::Press, "rail", 12, { { "planches", 2 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "rail_vif", 4, { { "rail", 4 }, { "chantepierre", 1 }, { "eclat_luminelle", 1 } });

		book.Add(Station::Press, "arc_bois", 1, { { "hampe", 3 }, { "lamelles", 3 } });
		book.Add(Station::Press, "arc_verdine", 1, { { "arc_bois", 1 }, { "plaque_verdine", 2 }, { "hampe", 1 } });
		book.Add(Station::Press, "arc_pli", 1, { { "arc_verdine", 1 }, { "plaque_aurine", 1 }, { "soie_pli", 2 } });
		book.Add(Station::Press, "fleche", 8, { { "hampe", 2 }, { "eclat_ferrane", 1 }, { "lamelles", 1 } });
		book.Add(Station::Press, "fleche", 8, { { "hampe", 1 }, { "os", 2 }, { "lamelles", 1 } });
		book.Add(Station::Press, "fleche_ardente", 4, { { "fleche", 4 }, { "eclat_braisite", 2 } });
		book.Add(Station::Press, "fleche_givre", 4, { { "fleche", 4 }, { "fourrure_givre", 1 } });
		book.Add(Station::Press, "fleche_eclat", 4, { { "fleche", 4 }, { "eclat_braisite", 1 }, { "eclat_sel", 1 } });
		book.Add(Station::Press, "flacon_souffle", 2, { { "fiole", 1 }, { "eclat_braisite", 3 }, { "poudrelle", 2 } });
		book.Add(Station::Press, "baton_ardent", 1, { { "hampe", 2 }, { "ecaille_braise", 3 }, { "noyau_ardent", 2 } });
		book.Add(Station::Press, "baton_creux", 1, { { "hampe", 2 }, { "echo", 1 }, { "voix_creuse", 3 } });

		book.Add(Station::Press, "cloche_etoile", 1, { { "plaque_aurine", 1 }, { "echo", 1 }, { "poussiere_etoile", 4 } });
		book.Add(Station::Press, "arc_couronne", 1, { { "arc_pli", 1 }, { "eclat_couronne", 4 } });
		book.Add(Station::Press, "baton_couronne", 1, { { "hampe", 2 }, { "eclat_couronne", 3 }, { "poussiere_etoile", 4 } });
		book.Add(Station::Press, "grappin", 1, { { "plaque_ferrane", 3 }, { "lamelles", 6 } });
		book.Add(Station::Press, "grappin_verdine", 1, { { "grappin", 1 }, { "plaque_verdine", 3 }, { "echo", 1 } });
		book.Add(Station::Press, "mangeoire", 1, { { "planches", 5 }, { "hampe", 2 }, { "epi_thermelle", 1 } });
		book.Add(Station::Press, "sifflet", 1, { { "flutier", 2 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "collier_ferrane", 1, { { "plaque_ferrane", 3 }, { "lamelles", 4 } });
		book.Add(Station::Press, "collier_verdine", 1, { { "collier_ferrane", 1 }, { "plaque_verdine", 3 } });
		book.Add(Station::Press, "collier_aurine", 1, { { "collier_verdine", 1 }, { "plaque_aurine", 3 } });
		for (const char* relic : { "relique_vif", "relique_rage", "relique_geant", "relique_gele", "relique_avide", "relique_double" })
			book.Add(Station::Press, relic, 1, { { "noyau_elite", 4 }, { "plaque_aurine", 2 } });
		book.Add(Station::Hearth, "sel_trempe", 3, { { "eclat_braisite", 1 }, { "noyau_elite", 1 } });
		book.Add(Station::Press, "casque_ferrane", 1, { { "plaque_ferrane", 4 } });
		book.Add(Station::Press, "jambieres_ferrane", 1, { { "plaque_ferrane", 5 } });
		book.Add(Station::Press, "bottes_ferrane", 1, { { "plaque_ferrane", 3 } });
		book.Add(Station::Press, "casque_fourrure", 1, { { "fourrure_givre", 4 }, { "lamelles", 2 } });
		book.Add(Station::Press, "jambieres_fourrure", 1, { { "fourrure_givre", 5 }, { "lamelles", 2 } });
		book.Add(Station::Press, "bottes_fourrure", 1, { { "fourrure_givre", 3 }, { "lamelles", 2 } });
		for (const std::string part : { "casque_", "jambieres_", "bottes_" })   // the better ones are made over the iron ones
		{
			book.Add(Station::Press, part + "verdine", 1, { { part + "ferrane", 1 }, { "plaque_verdine", 3 } });
			book.Add(Station::Press, part + "creux", 1, { { part + "ferrane", 1 }, { "voix_creuse", 2 } });
			book.Add(Station::Press, part + "ardent", 1, { { part + "ferrane", 1 }, { "ecaille_braise", 3 }, { "noyau_ardent", 1 } });
			book.Add(Station::Press, part + "pli", 1, { { part + "ferrane", 1 }, { "soie_pli", 3 } });
			book.Add(Station::Press, part + "cobalt", 1, { { part + "ferrane", 1 }, { "plaque_cobalt", 3 } });
		}
		book.Add(Station::Press, "marmite", 1, { { "plaque_ferrane", 3 }, { "bleuargile", 2 } });
		book.Add(Station::Pot, "ragout", 1, { { "racine_rouge", 2 }, { "filet_grille", 1 } });
		book.Add(Station::Pot, "soupe_courge", 2, { { "courge_fruit", 2 }, { "clochelume", 1 } });
		book.Add(Station::Pot, "brochette", 1, { { "piment_feu", 2 }, { "feuillete", 1 } });
		book.Add(Station::Pot, "tarte_baies", 1, { { "epi_thermelle", 2 }, { "baie_givre", 3 } });
		book.Add(Station::Pot, "tourte", 1, { { "epi_thermelle", 2 }, { "chapeau", 1 }, { "racine_rouge", 1 } });
		book.Add(Station::Pot, "festin", 1, { { "filet_grille", 1 }, { "racine_rouge", 2 }, { "courge_fruit", 1 }, { "piment_feu", 1 }, { "baie_givre", 2 } });
		book.Add(Station::Press, "pointes", 4, { { "schiste", 2 }, { "plaque_ferrane", 2 } });
		book.Add(Station::Hearth, "chapeau_grille", 1, { { "chapeau", 2 } });
		book.Add(Station::Press, "lampe_cristal", 2, { { "eclat_creux", 2 }, { "appareil", 2 } });
		book.Add(Station::Hand, "os_geant", 1, { { "os", 2 } });
		book.Add(Station::Press, "brique_os", 4, { { "os_geant", 2 }, { "sable_os", 2 } });
		book.Add(Station::Hand, "ambre_bloc", 1, { { "ambre", 2 } });
		book.Add(Station::Press, "lampe_ambre", 2, { { "ambre", 2 }, { "os", 2 } });
		book.Add(Station::Press, "charme_ambre", 1, { { "ambre", 8 }, { "plaque_verdine", 1 }, { "corde", 1 } });
		book.Add(Station::Press, "cloche_creuse", 1, { { "plaque_verdine", 1 }, { "echo", 1 }, { "eclat_creux", 6 } });
		book.Add(Station::Press, "marteau_geode", 1, { { "hampe", 2 }, { "noyau_geode", 4 }, { "plaque_verdine", 2 } });
		book.Add(Station::Press, "coque_geode", 1, { { "noyau_geode", 3 }, { "plaque_aurine", 1 } });
		book.Add(Station::Press, "lentille", 1, { { "eclat_creux", 6 }, { "plaque_aurine", 1 } });
		book.Add(Station::Press, "baton_cristal", 1, { { "eclat_creux", 5 }, { "hampe", 2 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Hand, "rouleau_algue", 1, { { "filet_grille", 1 }, { "algue", 2 } });
		book.Add(Station::Press, "palmes", 1, { { "nageoire", 4 }, { "algue", 4 } });
		book.Add(Station::Press, "masque", 1, { { "vitrail", 2 }, { "perle", 1 }, { "algue", 4 } });
		book.Add(Station::Press, "collier_perles", 1, { { "perle", 5 }, { "hampe", 1 } });
		book.Add(Station::Press, "baton_maree", 1, { { "perle", 3 }, { "dent_mer", 2 }, { "hampe", 2 } });
		book.Add(Station::Press, "sac_dos", 1, { { "corde", 2 }, { "lamelles", 12 } });
		book.Add(Station::Press, "grand_sac", 1, { { "sac_dos", 1 }, { "corde", 4 }, { "toison", 6 }, { "plaque_verdine", 2 } });
		book.Add(Station::Press, "aile_feuille", 1, { { "lamelles", 10 }, { "hampe", 4 } });
		book.Add(Station::Press, "aile_couronne", 1, { { "aile_pli", 1 }, { "eclat_couronne", 3 } });
		book.Add(Station::Press, "aile_pli", 1, { { "soie_pli", 4 }, { "plume", 4 }, { "hampe", 4 } });
		book.Add(Station::Press, "souffleur", 1, { { "plaque_ferrane", 2 }, { "appareil", 3 }, { "eclat_luminelle", 1 } });
		book.Add(Station::Press, "tremplin", 1, { { "planches", 2 }, { "lamelles", 6 }, { "plaque_ferrane", 1 } });
		book.Add(Station::Press, "fleche_etoile", 4, { { "fleche", 4 }, { "poussiere_etoile", 1 } });
		book.Add(Station::Press, "lampe_etoile", 2, { { "vitrail", 2 }, { "poussiere_etoile", 1 }, { "vitrail", 2 } });
		book.Add(Station::Press, "charme_etoile", 1, { { "plaque_aurine", 2 }, { "poussiere_etoile", 6 }, { "echo", 1 } });

		// ---- At the urn: something to carry it, something from the water, something from the land ----
		book.Add(Station::Still, "breuvage_foulee", 2, { { "fiole", 2 }, { "corallin", 1 }, { "epi_thermelle", 2 } });
		book.Add(Station::Still, "breuvage_plume", 2, { { "fiole", 2 }, { "voilefin", 1 }, { "plume", 1 } });
		book.Add(Station::Still, "breuvage_pierre", 2, { { "fiole", 2 }, { "raie_schiste", 1 }, { "eclat_braisite", 2 } });
		book.Add(Station::Still, "breuvage_abime", 2, { { "fiole", 2 }, { "aveugline", 1 }, { "gousse_perlune", 1 } });
		book.Add(Station::Still, "breuvage_baume", 2, { { "fiole", 2 }, { "givrelle", 1 }, { "clochelume", 2 } });
		book.Add(Station::Still, "breuvage_ardeur", 2, { { "fiole", 2 }, { "anguille", 1 }, { "eclat_verdine", 1 } });

		// ---- With a Pedlar: a few of these each day (GameSession::Offers) ----
		book.Add(Station::Trade, "echo", 1, { { "eclat_ferrane", 26 }, { "nectar", 4 } });
		book.Add(Station::Trade, "marqueterie", 8, { { "ocrelle", 6 }, { "rosepierre", 6 } });
		book.Add(Station::Trade, "marqueterie", 16, { { "galette", 3 } });
		book.Add(Station::Trade, "perlune", 3, { { "clochelume", 6 } });
		book.Add(Station::Trade, "thermelle", 4, { { "feuillet", 5 } });
		book.Add(Station::Trade, "eclat_verdine", 4, { { "feuillete", 6 } });
		book.Add(Station::Trade, "eclat_luminelle", 5, { { "gousse_perlune", 6 } });
		book.Add(Station::Trade, "eclat_braisite", 5, { { "lamellier", 10 } });
		book.Add(Station::Trade, "vitrail", 10, { { "poudrelle", 16 }, { "eclat_braisite", 2 } });
		book.Add(Station::Trade, "infusion", 2, { { "epi_thermelle", 8 } });
		book.Add(Station::Trade, "plaque_ferrane", 3, { { "eclat_verdine", 2 }, { "feuillet", 4 } });
		book.Add(Station::Trade, "nacre", 16, { { "eclat_luminelle", 3 } });
		book.Add(Station::Trade, "plume", 6, { { "echo", 1 }, { "galette", 4 } });
		book.Add(Station::Trade, "cruche", 1, { { "bleuargile", 10 } });

		// ---- At the hearth: the shard of braisite under the pile burns ----
		book.Add(Station::Hearth, "plaque_ferrane", 1, { { "eclat_braisite", 1 }, { "eclat_ferrane", 2 } });
		book.Add(Station::Hearth, "plaque_verdine", 1, { { "eclat_braisite", 2 }, { "plaque_ferrane", 1 }, { "eclat_verdine", 2 } });
		book.Add(Station::Hearth, "plaque_aurine", 1, { { "eclat_braisite", 2 }, { "eclat_aurine", 3 } });
		book.Add(Station::Hearth, "cruche", 1, { { "eclat_braisite", 1 }, { "bleuargile", 4 } });
		book.Add(Station::Hearth, "vitrail", 4, { { "eclat_braisite", 1 }, { "poudrelle", 4 } });
		book.Add(Station::Hearth, "fiole", 4, { { "eclat_braisite", 1 }, { "poudrelle", 2 } });
		for (const char* fish : { "raie_schiste", "corallin", "givrelle" }) book.Add(Station::Hearth, "filet_grille", 2, { { "eclat_braisite", 1 }, { fish, 2 } });
		book.Add(Station::Hearth, "sel_trempe", 1, { { "eclat_braisite", 2 }, { "echo", 1 }, { "eclat_luminelle", 3 } });
		book.Add(Station::Hearth, "feuillete", 2, { { "eclat_braisite", 1 }, { "feuillet", 3 } });
		book.Add(Station::Hearth, "galette", 2, { { "eclat_braisite", 1 }, { "epi_thermelle", 4 } });
		book.Add(Station::Hearth, "infusion", 1, { { "eclat_braisite", 1 }, { "clochelume", 2 }, { "nectar", 1 } });
	}
}
