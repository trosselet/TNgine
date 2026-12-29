#include "Talents.h"

#include <sstream>

namespace Strates
{
	const std::vector<Talent>& Talents::All()
	{
		static const std::vector<Talent> all = {
			{ "bras", Calling::Delver, 3, "Strong Arms", "digs a quarter faster", { .Dig = 0.25f } },
			{ "oeil", Calling::Delver, 3, "Keen Eye", "ore gives twice as much more often", { .Finds = 0.12f } },
			{ "filon", Calling::Delver, 7, "Vein Miner", "the whole vein comes along (Ctrl: one ore only)", { .Veins = true } },
			{ "roche", Calling::Delver, 7, "Stone Skin", "blows hurt less", { .Warding = 0.18f } },
			{ "allonge", Calling::Delver, 12, "Long Reach", "reaches a block and a half further", { .Reach = 1.5f } },
			{ "souffle", Calling::Delver, 12, "Deep Lungs", "one breath lasts twice as long", { .Lungs = 0.5f } },

			{ "poigne", Calling::Keeper, 3, "Heavy Hand", "strikes a quarter harder by hand", { .Blows = 0.25f } },
			{ "visee", Calling::Keeper, 3, "Steady Aim", "shots hit a quarter harder", { .Aim = 0.25f } },
			{ "butin", Calling::Keeper, 7, "Victor", "each win gives vigour back", { .Spoils = 8.0f } },
			{ "cuir", Calling::Keeper, 7, "Thick Hide", "blows hurt less", { .Warding = 0.12f } },
			{ "rage", Calling::Keeper, 12, "Last Stand", "far stronger when badly hurt", { .Fury = 0.6f } },
			{ "percee", Calling::Keeper, 12, "Piercing Shot", "shots go through one more creature", { .Pierce = 1 } },

			{ "pas", Calling::Wanderer, 3, "Light Feet", "a tenth quicker", { .Pace = 0.10f } },
			{ "sang", Calling::Wanderer, 3, "Warm Blood", "keeps more of the warmth in", { .Insulation = 0.25f } },
			{ "chute", Calling::Wanderer, 7, "Soft Landing", "falls hurt half as much", { .Ballast = 0.5f } },
			{ "grimpe", Calling::Wanderer, 7, "Climber", "hold the jump against a wall to climb", { .Climbs = true } },
			{ "bond", Calling::Wanderer, 12, "Second Jump", "jump once more in the air", { .Leaps = 1 } },
			{ "second", Calling::Wanderer, 12, "Second Wind", "vigour always comes back a little", { .Mends = 0.5f } },
		};
		return all;
	}

	bool Talents::Take(std::size_t talent, const Callings& callings)
	{
		if (talent >= m_Has.size() || m_Has[talent] || !Reached(talent, callings)) return false;
		m_Has[talent] = true;
		m_Has[Rival(talent)] = false;
		return true;
	}

	int Talents::Waiting(const Callings& callings) const
	{
		int count = 0;
		for (std::size_t i = 0; i < m_Has.size(); i += 2) count += !m_Has[i] && !m_Has[i + 1] && Reached(i, callings);
		return count;
	}

	Boons Talents::Sum() const
	{
		Boons sum;
		for (std::size_t i = 0; i < m_Has.size(); ++i) if (m_Has[i]) sum += All()[i].Worth;
		return sum;
	}

	std::string Talents::Save() const
	{
		std::string text;
		for (std::size_t i = 0; i < m_Has.size(); ++i) if (m_Has[i]) text += std::string(All()[i].Key) + ' ';
		return text;
	}

	void Talents::Load(const std::string& text)
	{
		std::istringstream in(text);
		for (std::string key; in >> key;)
			for (std::size_t i = 0; i < m_Has.size(); ++i)
				if (key == All()[i].Key && !m_Has[Rival(i)]) m_Has[i] = true;
	}
}
