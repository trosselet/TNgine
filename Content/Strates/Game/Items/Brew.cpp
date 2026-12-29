#include "Brew.h"
#include "Facts.h"

#include <algorithm>
#include <sstream>

#include <Game/Player/Vitals.h>
#include <Game/Render/Sprites.h>

namespace Strates
{
	bool Brew::Use(UseContext& context) const
	{
		if (!context.Drunk) return false;
		context.Drunk->Drink(*this, m_Seconds);
		context.Told = Name() + ": " + m_Told;
		context.Pause = 0.6f;
		return true;
	}

	std::vector<Pixel> Brew::Picture(const TileSet&, int size) const { return Sprites::Draw("potion", m_Color, size); }

	bool Meal::Use(UseContext& context) const
	{
		if (!context.Who || !Brew::Use(context)) return false;
		context.Who->Feed(m_Warmth, m_Vigour);
		return true;
	}

	std::vector<Pixel> Meal::Picture(const TileSet&, int size) const { return Sprites::DrawFor(Key(), "bowl", m_Color, size); }

	void Draughts::Drink(const Brew& brew, float seconds)
	{
		if (brew.Fills()) std::erase_if(m_All, [&](const Draught& one) { return one.What != &brew && one.What->Fills(); });
		const auto same = std::find_if(m_All.begin(), m_All.end(), [&](const Draught& one) { return one.What == &brew; });
		if (same != m_All.end()) same->Left = std::max(same->Left, seconds);
		else m_All.push_back({ &brew, seconds });
	}

	void Draughts::Update(float dt)
	{
		std::erase_if(m_All, [dt](Draught& one) { return (one.Left -= dt) <= 0.0f; });
	}

	Boons Draughts::Sum() const
	{
		Boons sum;
		for (const Draught& one : m_All) sum += one.What->Worth();
		return sum;
	}

	std::string Draughts::Save() const
	{
		std::ostringstream out;
		for (const Draught& one : m_All) out << one.What->Key() << ' ' << one.Left << ' ';
		return out.str();
	}

	void Draughts::Load(const std::string& text, const ItemRegistry& items)
	{
		m_All.clear();
		std::istringstream in(text);
		std::string key;
		for (float left; in >> key >> left;)
			if (const auto* brew = dynamic_cast<const Brew*>(items.Find(key))) Drink(*brew, std::min(left, brew->Seconds()));
	}

	void Brew::Tell(const ItemStack& /*stack*/, Lines& out) const
	{
		const int seconds = int(m_Seconds);
		out.push_back(seconds < 60 ? m_Told + ", " + std::to_string(seconds) + " s" : m_Told + ", " + std::to_string(seconds / 60) + " min" + (seconds % 60 ? " " + std::to_string(seconds % 60) : ""));
	}

	void Meal::Tell(const ItemStack& stack, Lines& out) const
	{
		out.push_back("+" + Facts::Number(m_Warmth) + " warmth, +" + Facts::Number(m_Vigour) + " vigour");
		Brew::Tell(stack, out);
	}
}
