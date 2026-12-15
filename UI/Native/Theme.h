#ifndef UI_THEME_H__INCLUDED
#define UI_THEME_H__INCLUDED

#include "UITypes.h"

namespace TNgine::UI
{
	// Every widget reads its look from the theme: restyle the whole UI in one place.
	struct Theme
	{
		Color Text          = Color::Hex(0xE6E9EF);
		Color TextDim       = Color::Hex(0x8B93A5);
		Color Accent        = Color::Hex(0x4C8DFF);
		Color AccentHover   = Color::Hex(0x6BA1FF);
		Color AccentText    = Color::Hex(0xFFFFFF);

		Color WindowBg      = Color::Hex(0x15181E);   // opaque: blending is linear, even 3% of a bright scene shows through
		Color WindowBorder  = Color::Hex(0x2A303B);
		Color TitleText     = Color::Hex(0xE6E9EF);
		Color Separator     = Color::Hex(0x2A303B);

		Color Widget        = Color::Hex(0x232833);
		Color WidgetHover   = Color::Hex(0x2D3442);
		Color WidgetActive  = Color::Hex(0x384154);
		Color WidgetBorder  = Color::Hex(0x343B49);
		Color Knob          = Color::Hex(0xF2F4F8);

		float32 FontSize = 15.0f;
		float32 HeadingSize = 20.0f;
		float32 TitleSize = 15.0f;

		float32 WindowRadius = 10.0f;
		float32 WidgetRadius = 6.0f;
		float32 WindowPadding = 14.0f;
		float32 Spacing = 8.0f;
		float32 WidgetHeight = 30.0f;
		float32 TitleBarHeight = 38.0f;
		float32 BorderWidth = 1.0f;

		// Window edges snap to the screen edges and to other windows closer than this
		// (0: off); WindowSnapGap is the space kept between snapped windows and screen edges.
		float32 WindowSnap = 10.0f;
		float32 WindowSnapGap = 8.0f;

		Shadow WindowShadow = { Color(0.0f, 0.0f, 0.0f, 0.45f), { 0.0f, 8.0f }, 24.0f };

		// Seconds-based easing speed for hover/press animations.
		float32 AnimationSpeed = 14.0f;

		static Theme Dark() { return Theme{}; }

		static Theme Light()
		{
			Theme t;
			t.Text = Color::Hex(0x1C2230);
			t.TextDim = Color::Hex(0x6A7385);
			t.WindowBg = Color::Hex(0xF7F8FA);
			t.WindowBorder = Color::Hex(0xD8DCE3);
			t.TitleText = Color::Hex(0x1C2230);
			t.Separator = Color::Hex(0xE1E4EA);
			t.Widget = Color::Hex(0xE9ECF1);
			t.WidgetHover = Color::Hex(0xDEE2E9);
			t.WidgetActive = Color::Hex(0xD2D7E0);
			t.WidgetBorder = Color::Hex(0xCDD2DB);
			t.Knob = Color::Hex(0xFFFFFF);
			t.WindowShadow = { Color(0.0f, 0.0f, 0.0f, 0.18f), { 0.0f, 6.0f }, 20.0f };
			return t;
		}
	};
}

#endif // !UI_THEME_H__INCLUDED
