#include "Backdrop.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <Game/Base/Noise.h>

#include "Look.h"

using namespace TNgine;

namespace Craft
{
	namespace
	{
		constexpr float kStep = 12.0f;   // everything stands on this grid: they are blocks, seen from far

		struct Range { std::uint32_t Color; float Foot, Tall, Wide, Pace; };   // Foot: share of the height; Pace: units a second

		void Put(UI::Context& ui, float x, float y, float width, float height, UI::Color color)
		{
			UI::BoxStyle style = Block(width, height, color);
			style.Floating = true;
			style.Offset = { x, y };
			Fill(ui, "", style);
		}
	}

	void Backdrop(UI::Context& ui, float width, float height, float time)
	{
		static const Strates::Noise noise(4117);
		UI::BoxStyle view = Block(width, height, UI::Color::Hex(0x2F4A63));
		view.Floating = true;
		view.Anchor = view.Pivot = { 0.5f, 0.5f };
		view.ClipChildren = true;
		ui.BeginBox("decor", view);

		// The sky: flat bands, warmer towards the ground.
		constexpr std::array<std::uint32_t, 7> kSky = { 0x2F4A63, 0x44647A, 0x67838C, 0x9AA294, 0xD0B28C, 0xEDB47C, 0xF3A56A };
		float top = 0.0f;
		for (std::size_t i = 0; i < kSky.size(); ++i)
		{
			const float tall = height * (0.17f - 0.013f * float(i));
			Put(ui, 0.0f, top, width, tall + 1.0f, UI::Color::Hex(kSky[i]));
			top += tall;
		}
		const float sun = std::floor(width * 0.72f / kStep) * kStep, noon = std::floor(height * 0.36f / kStep) * kStep;
		Put(ui, sun - 2.0f * kStep, noon - 3.0f * kStep, 4.0f * kStep, 6.0f * kStep, UI::Color::Hex(0xFFE3A8));
		Put(ui, sun - 3.0f * kStep, noon - 2.0f * kStep, 6.0f * kStep, 4.0f * kStep, UI::Color::Hex(0xFFE3A8));

		// Three ranges of hills, the nearer the darker and the faster.
		for (const Range& range : { Range{ 0xC98F78, 0.66f, 9.0f, 0.10f, 2.5f }, { 0x8E6678, 0.76f, 8.0f, 0.13f, 5.0f }, { 0x4F4A66, 0.86f, 7.0f, 0.17f, 9.0f } })
		{
			const float moved = time * range.Pace;
			const int first = int(std::floor(moved / kStep));
			for (int i = 0; float(i - 1) * kStep < width;)
			{
				const auto rise = [&](int at) { return std::floor((noise.Fractal(float(first + at) * range.Wide, range.Pace, 2) + 0.35f) * range.Tall); };
				const int from = i;
				const float tall = rise(i);
				while (float(i - 1) * kStep < width && rise(i) == tall) ++i;   // one box for a flat stretch
				const float y = std::floor(height * range.Foot / kStep) * kStep - tall * kStep;
				Put(ui, float(first + from) * kStep - moved, y, float(i - from) * kStep, height - y, UI::Color::Hex(range.Color));
			}
		}

		// The ground: moss, then the beds one digs through. Trees stand on it.
		constexpr float kNear = 24.0f, kPace = 14.0f;
		const float moved = time * kPace;
		const int first = int(std::floor(moved / kNear));
		const auto ground = [&](int at) { return std::floor(height * 0.86f / kNear) * kNear - std::floor((noise.Fractal(float(at) * 0.13f, 7.0f, 2) + 0.4f) * 3.0f) * kNear; };
		for (int i = -2; float(i - 3) * kNear < width; ++i)
		{
			const int at = first + i;
			const float x = float(at) * kNear - moved;
			if (Strates::HashCell(at, 0, 3, 11) % 7 == 0 && Strates::HashCell(at - 1, 0, 3, 11) % 7 != 0)   // a tree in flat layers
			{
				const float y = ground(at), tall = float(3 + Strates::HashCell(at, 1, 3, 11) % 3) * kNear;
				Put(ui, x + 6.0f, y - tall, 12.0f, tall, UI::Color::Hex(0x4A3340));
				for (int bed = 0; bed < 3; ++bed) Put(ui, x + 12.0f - 18.0f * float(3 - bed), y - tall - float(bed) * 20.0f + 8.0f, 36.0f * float(3 - bed), 12.0f, UI::Color::Hex(bed % 2 ? 0x2F6F66 : 0x265A58));
			}
		}
		constexpr std::array<std::uint32_t, 5> kBeds = { 0x5A3B4C, 0x4A3044, 0xA8743F, 0x5B5474, 0x33304C };
		for (int i = -1; float(i - 1) * kNear < width; ++i)
		{
			const int at = first + i;
			const float x = float(at) * kNear - moved;
			float y = ground(at);
			Put(ui, x, y, kNear, 9.0f, UI::Color::Hex(Strates::HashCell(at, 2, 3, 11) % 2 ? 0x3F9A80 : 0x378C76));
			y += 9.0f;
			for (std::size_t bed = 0; bed < kBeds.size() && y < height; ++bed)
			{
				const float tall = bed == 0 ? 27.0f : 21.0f;
				const bool dark = Strates::HashCell(at, int(bed), 4, 11) % 3 == 0;
				Put(ui, x, y, kNear, bed + 1 == kBeds.size() ? height - y : tall, UI::Color::Lerp(UI::Color::Hex(kBeds[bed]), Dark(), dark ? 0.16f : 0.0f));
				y += tall;
			}
		}
		ui.EndBox();
	}
}
