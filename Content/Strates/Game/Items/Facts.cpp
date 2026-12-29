#include "Facts.h"

#include <cctype>
#include <cmath>
#include <format>

#include "Rune.h"

namespace Strates::Facts
{
	std::string Number(float value)
	{
		const float rounded = std::round(value * 10.0f) / 10.0f;
		return rounded == std::round(rounded) ? std::format("{:.0f}", rounded) : std::format("{:.1f}", rounded);
	}

	std::string Percent(float share) { return std::format("{:.0f}%", share * 100.0f); }

	std::string TitleOf(const ItemStack& stack)
	{
		std::string title = stack.Temper > 0 ? std::format("{} +{}", stack.What->Name(), stack.Temper) : stack.What->Name();
		if (stack.Set) title += std::format(", {}", stack.Set->Name());
		return title;
	}

	std::vector<std::string> Of(const ItemStack& stack)
	{
		std::vector<std::string> lines;
		if (stack.Empty()) return lines;
		const Item& item = *stack.What;
		if (item.Kind() == Gear::Arm || item.Kind() == Gear::Tool)
		{
			lines.push_back(std::format("Strikes {}, {} times a second", Number(item.Strength() * stack.Power()), Number(1.0f / (item.Rest() * (1.0f - stack.Runes().Haste)))));
			if (item.Reach() > 4.0f) lines.push_back("Reaches further");
			if (item.Sweeps() > 0.0f) lines.push_back(std::format("Those around take {} of it", Percent(item.Sweeps())));
			if (item.Dazes() > 0.0f) lines.push_back("Whoever it strikes reels");
			if (item.OnDazed() > 1.0f) lines.push_back(std::format("{} times harder on whoever reels", Number(item.OnDazed())));
		}
		if (item.Guards() > 0.0f) lines.push_back(std::format("Takes {} of a blow from the front", Percent(item.Guards())));
		item.Tell(stack, lines);
		if (stack.Set) lines.push_back(std::format("{}: {}", stack.Set->Name(), stack.Set->Told()));
		if (const int whole = stack.Lifetime(); whole > 0) lines.push_back(std::format("Uses left: {} of {}", whole - stack.Wear, whole));
		for (std::string& line : lines) line[0] = char(std::toupper(static_cast<unsigned char>(line[0])));
		return lines;
	}

	std::string Sheet(const ItemStack& stack)
	{
		if (stack.Empty()) return {};
		std::string text = TitleOf(stack);
		for (const std::string& line : Of(stack)) text += "\n" + line;
		return text;
	}
}
