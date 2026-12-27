#include "Errands.h"

#include <algorithm>
#include <sstream>

#include <Game/Base/Noise.h>

namespace Strates
{
	namespace
	{
		struct Wish { const char* Key; int Count; int From; };   // From: how many errands one must have done
		const Wish kThings[] = {
			{ "feuillet", 6, 0 }, { "eclat_ferrane", 10, 0 }, { "clochelume", 8, 0 }, { "epi_thermelle", 8, 0 }, { "planches", 40, 0 }, { "eclat_braisite", 16, 0 }, { "vitrail", 10, 0 },
			{ "raie_schiste", 3, 2 }, { "nectar", 3, 2 }, { "filet_grille", 4, 2 }, { "galette", 5, 2 }, { "plaque_ferrane", 6, 3 }, { "anguille", 2, 4 }, { "plaque_verdine", 3, 5 }, { "breuvage_baume", 2, 5 }, { "eclat_aurine", 6, 7 }, { "voilefin", 2, 7 },
		};
		const Wish kFoes[] = { { "grisou", 4, 0 }, { "esquille", 4, 1 }, { "veilleur", 2, 4 }, { "voilier", 4, 6 }, { "plieuse", 3, 7 } };
		const Wish kThanks[] = { { "galette", 3, 0 }, { "infusion", 2, 0 }, { "eclat_luminelle", 5, 0 }, { "marqueterie", 16, 0 }, { "echo", 1, 1 }, { "breuvage_foulee", 2, 2 }, { "breuvage_pierre", 2, 2 }, { "breuvage_ardeur", 2, 4 }, { "plaque_verdine", 2, 4 }, { "coeur_strate", 1, 8 } };

		template<std::size_t N> const Wish& Pick(const Wish (&from)[N], int helped, Random& dice)
		{
			int open = 0;
			for (const Wish& wish : from) open += wish.From <= helped;
			return from[dice.Range(0, open - 1)];   // sorted by From
		}
	}

	std::string Errands::NameOf(const Giver& who)
	{
		static const char* const first[] = { "Or", "Mae", "Tul", "Ise", "Bra", "Nen", "Dov", "Ys", "Cal", "Hem", "Lio", "Sar" };
		static const char* const last[] = { "win", "dra", "mek", "lis", "ven", "tho", "ra", "nel", "bes", "kin" };
		const std::uint32_t dice = HashCell(who.X, who.Who, who.Z, 77);
		return std::string(first[dice % std::size(first)]) + last[(dice >> 8) % std::size(last)];
	}

	int Errands::TurnOf(const Giver& who) const
	{
		for (const auto& [giver, times] : m_Turns) if (giver == who) return times;
		return 0;
	}

	Errand Errands::AskedBy(const Giver& who) const
	{
		if (const Taken* taken = Find(who)) return taken->What;
		const int turn = TurnOf(who);
		Random dice(HashCell(who.X * 8 + who.Who, turn, who.Z, m_Seed));
		Errand errand;
		const float kind = dice.Unit();
		if (kind < 0.18f && IsHamlet)
		{
			const int first = dice.Range(0, 7);
			static const glm::ivec2 ways[8] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
			for (int i = 0; i < 8 && errand.What != Errand::Kind::Carry; ++i)
				if (const glm::ivec2 there = who.Square() + ways[(first + i) % 8]; IsHamlet(there)) { errand.What = Errand::Kind::Carry; errand.To = there; }
		}
		else if (kind < 0.42f)
		{
			const Wish& foe = Pick(kFoes, m_Helped, dice);
			errand = { Errand::Kind::Cull, foe.Key, foe.Count, {}, {} };
		}
		else if (kind < 0.52f && m_Helped > 0) errand.What = Errand::Kind::Open;
		if (errand.What == Errand::Kind::Bring)
		{
			const Wish& thing = Pick(kThings, m_Helped, dice);
			errand.Of = thing.Key;
			errand.Count = thing.Count;
		}
		// Salt to temper with, always, and something else.
		const Wish& thanks = Pick(kThanks, m_Helped, dice);
		errand.Thanks = { { "sel_trempe", (errand.What == Errand::Kind::Open ? 3 : 1) + dice.Range(0, 1) + std::min(3, m_Helped / 5) }, { thanks.Key, thanks.Count } };
		return errand;
	}

	const Errands::Taken* Errands::Find(const Giver& who) const
	{
		for (const Taken& taken : m_Taken) if (taken.From == who) return &taken;
		return nullptr;
	}

	bool Errands::Take(const Giver& who)
	{
		if (Find(who) || int(m_Taken.size()) >= kMost) return false;
		m_Taken.push_back({ who, AskedBy(who), 0 });
		return true;
	}

	void Errands::Drop(const Giver& who) { std::erase_if(m_Taken, [&](const Taken& taken) { return taken.From == who; }); }

	int Errands::Progress(const Taken& taken, const Inventory& bag, const ItemRegistry& items) const
	{
		if (taken.What.What != Errand::Kind::Bring) return std::min(taken.Done, taken.What.Count);
		const Item* item = items.Find(taken.What.Of);
		return item ? std::min(bag.CountOf(*item), taken.What.Count) : 0;
	}

	bool Errands::IsDone(const Taken& taken, const Inventory& bag, const ItemRegistry& items) const { return Progress(taken, bag, items) >= taken.What.Count; }

	std::optional<std::vector<Strates::Drop>> Errands::Finish(const Giver& who, Inventory& bag, const ItemRegistry& items)
	{
		const Taken* taken = Find(who);
		if (!taken || !IsDone(*taken, bag, items)) return {};
		if (taken->What.What == Errand::Kind::Bring) bag.Take(*items.Find(taken->What.Of), taken->What.Count);
		std::vector<Strates::Drop> thanks = taken->What.Thanks;
		Drop(who);
		++m_Helped;
		const auto known = std::find_if(m_Turns.begin(), m_Turns.end(), [&](const auto& one) { return one.first == who; });
		if (known != m_Turns.end()) ++known->second;
		else m_Turns.push_back({ who, 1 });
		return thanks;
	}

	void Errands::Fell(const std::string& creature)
	{
		for (Taken& taken : m_Taken) if (taken.What.What == Errand::Kind::Cull && taken.What.Of == creature) ++taken.Done;
	}

	void Errands::Opened()
	{
		for (Taken& taken : m_Taken) if (taken.What.What == Errand::Kind::Open) ++taken.Done;
	}

	std::optional<Giver> Errands::Reach(glm::ivec2 square)
	{
		for (Taken& taken : m_Taken)
			if (taken.What.What == Errand::Kind::Carry && taken.What.To == square && taken.Done == 0) { taken.Done = 1; return taken.From; }
		return {};
	}

	// "helped | x z who turn ... | x z who done kind of count toX toZ thanks n thanks n | ..."; the errand
	// is written whole: what is asked must not change on the way.
	std::string Errands::Save() const
	{
		std::ostringstream out;
		out << m_Helped << " | ";
		for (const auto& [who, turn] : m_Turns) out << who.X << ' ' << who.Z << ' ' << who.Who << ' ' << turn << ' ';
		for (const Taken& taken : m_Taken)
		{
			const Errand& what = taken.What;
			out << "| " << taken.From.X << ' ' << taken.From.Z << ' ' << taken.From.Who << ' ' << taken.Done << ' ' << int(what.What) << ' ' << (what.Of.empty() ? "-" : what.Of) << ' ' << what.Count << ' ' << what.To.x << ' ' << what.To.y << ' ';
			for (const Strates::Drop& thanks : what.Thanks) out << thanks.Item << ' ' << thanks.Count << ' ';
		}
		return out.str();
	}

	void Errands::Load(const std::string& text)
	{
		m_Taken.clear();
		m_Turns.clear();
		m_Helped = 0;
		std::istringstream parts(text);
		std::string part;
		for (int i = 0; std::getline(parts, part, '|'); ++i)
		{
			std::istringstream in(part);
			if (i == 0) { in >> m_Helped; continue; }
			if (i == 1) { Giver who; for (int turn; in >> who.X >> who.Z >> who.Who >> turn;) m_Turns.push_back({ who, turn }); continue; }
			Taken taken;
			int kind = 0;
			if (!(in >> taken.From.X >> taken.From.Z >> taken.From.Who >> taken.Done >> kind >> taken.What.Of >> taken.What.Count >> taken.What.To.x >> taken.What.To.y) || kind < 0 || kind > 3) continue;
			taken.What.What = Errand::Kind(kind);
			if (taken.What.Of == "-") taken.What.Of.clear();
			for (Strates::Drop thanks; in >> thanks.Item >> thanks.Count;) taken.What.Thanks.push_back(thanks);
			if (int(m_Taken.size()) < kMost) m_Taken.push_back(std::move(taken));
		}
	}
}
