#include "Tips.h"

#include <sstream>

#include <Game/Blocks/Block.h>
#include <Game/Items/Item.h>

namespace Strates
{
	const std::vector<Tip>& Tips::All()
	{
		using S = const Situation&;
		// The most pressing first.
		static const std::vector<Tip> all = {
			{ "souffle", "gousse_perlune", "You are running out of breath. Swim up: hold Space.", [](S s) { return s.Breath < 45.0f; } },
			{ "froid", "lampion", "You are getting cold, and then it hurts. Stand by a light or eat something warm.", [](S s) { return s.Warmth < 45.0f; } },
			{ "blessure", "galette", "You are badly hurt. Eat, stay warm and keep away: it mends by itself.", [](S s) { return s.Vigour < 40.0f; } },
			{ "trop_dur", "burin_ferrane", "Too hard for what you hold: it would break and leave nothing. The top of the screen shows the tool it needs.",
				[](S s) { return s.Digging && s.Digging->Grade() > 0 && !(s.Held && s.Held->Harvests(*s.Digging)); } },
			{ "pioche", "burin_bois", "Stone is slow by hand. Make a Wooden Pickaxe in the bag (E): planks and sticks.",
				[](S s) { return s.Digging && s.Digging->GetMatter() == Matter::Rock && s.Digging->Hardness() >= 1.0f && !(s.Held && s.Held->BreakingSpeed(*s.Digging) > 1.0f); } },
			{ "nuit", "lit", "Night is coming, and creatures with it. Put lights around you, or sleep in a Bed.", [](S s) { return s.Outside && s.Night > 0.25f; } },
			{ "usure", "meule", "What you hold is nearly worn out. A Grindstone, made at the Crafting Table, repairs it with what it is made of.", [](S s) { return s.Held && s.Held->Lifetime() > 0 && s.Left < 0.12f; } },
			{ "sac_plein", "rangement", "The bag is nearly full. Put things in a Chest: tables nearby use what is in it, and the bag has a button to send them there.", [](S s) { return s.Free <= 4; } },
			{ "tonneau", "tonneau", "Right click a Barrel with a stack in hand to fill it (Shift: all the bag has of it). Empty hand: a stack comes out.", [](S s) { return s.Has("tonneau") > 0; } },
			{ "porter", "rangement", "A full Chest or Barrel can be carried: crouch (Ctrl) and right click it with an empty hand.", [](S s) { return s.Has("rangement") + s.Has("tonneau") > 0; } },
			{ "buches", "lamellier", "Press E: a Log makes Planks, and Planks make Sticks, tools and a Crafting Table.", [](S s) { return s.Has("lamellier") > 0; } },
			{ "abattage", "serpe_bois", "Cut a tree at its foot with an axe: all of it comes down. Crouch (Ctrl) to take one log only.", [](S s) { return s.Has("serpe_bois") > 0; } },
			{ "etabli", "presse", "Put the Crafting Table down, then right click it. Far more can be made there.", [](S s) { return s.Has("presse") > 0; } },
			{ "rappel", "presse", "In the Guide (G), press Keep in view on a recipe: what you still need for it stays on the screen.", [](S s) { return s.Has("presse") > 0 || s.Has("burin_ocrelle") > 0; } },
			{ "graines", "thermelle", "Seeds grow on bare Dirt: dig off the green Moss, then right click the Dirt with the seeds in hand.", [](S s) { return s.Has("thermelle") > 0; } },
			{ "recolte", "epi_thermelle", "Right click a ripe crop to pick it: it grows again. Keep the button held to pick a whole row.", [](S s) { return s.Has("epi_thermelle") > 0; } },
			{ "minerai", "eclat_ferrane", "Raw Iron melts in a Furnace, with Coal. Iron Plates make better tools.", [](S s) { return s.Has("eclat_ferrane") > 0; } },
			{ "lumiere", "lampion", "Put Lanterns where you live and dig: they keep you warm, and creatures away.", [](S s) { return s.Has("lampion") > 0; } },
			{ "nasse", "nasse", "Put the Fish Trap at the bottom of the water, with water all around: it fishes while you do other things.", [](S s) { return s.Has("nasse") > 0; } },
			{ "epouvantail", "epouvantail", "Put your Scarecrow in the middle of your base: hostile creatures no longer appear within 24 blocks of it.", [](S s) { return s.Has("epouvantail") > 0; } },
			{ "marques", "lampion", "Press L: the ground shows where creatures can come. Red: now. Yellow: at night. Light it up to keep them away.", [](S s) { return s.Has("lampion") > 0 && s.Has("burin_bois") > 0; } },
			{ "armure", "casque_ferrane", "Right click with a piece of armour in hand to wear it.",
				[](S s) { return s.Has("casque_ferrane") + s.Has("casque_verdine") + s.Has("casque_cobalt") > 0; } },
			{ "hameau", "borne", "A hamlet is near. Its people have work for you, and its Travel Stone brings you back.", [](S s) { return s.Hamlet; } },
			{ "cloche", "cloche", "This bell calls something great. Be well armed before you ring it.", [](S s) { return s.Has("cloche") > 0; } },
			{ "bon_outil", "burin_bois", "Press R: the best tool you carry for the block you look at comes in your hand. Facing a foe, the best weapon.",
				[](S s) { return (s.Has("burin_bois") + s.Has("burin_ocrelle") > 0) + (s.Has("racloir_bois") + s.Has("racloir_ocrelle") > 0) + (s.Has("serpe_bois") + s.Has("serpe_ocrelle") > 0) >= 2; } },
			{ "guide", "bibliotheque", "Press G for the Guide. In the bag, point at anything: hold Shift for what it is good for, press G for more.", [](S s) { return s.Has("planches") > 0 || s.Has("schiste") > 0; } },
		};
		return all;
	}

	void Tips::Update(const Situation& now, float dt)
	{
		if (!On) return;
		if (!m_Begun)
		{
			m_Begun = true;
			for (const Tip& tip : All()) if (tip.When(now)) m_Told.insert(tip.Key);
			return;
		}
		if (m_Current)
		{
			if ((m_Age += dt) < kShown) return;
			m_Current = nullptr;
			m_Wait = kQuiet;
		}
		if ((m_Wait -= dt) > 0.0f) return;
		for (const Tip& tip : All())
		{
			if (m_Told.contains(tip.Key) || !tip.When(now)) continue;
			m_Told.insert(tip.Key);
			m_Current = &tip;
			m_Age = 0.0f;
			return;
		}
	}

	std::string Tips::Save() const
	{
		std::string out = m_Begun ? "-" : "";   // begun, even with nothing told yet
		for (const std::string& key : m_Told) out += ' ' + key;
		return out;
	}

	void Tips::Load(const std::string& text)
	{
		m_Told.clear();
		m_Current = nullptr;
		m_Begun = false;
		std::istringstream in(text);
		for (std::string key; in >> key;) { m_Begun = true; if (key != "-") m_Told.insert(key); }
	}
}
