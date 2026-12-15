#ifndef UI_THEME_H__INCLUDED
#define UI_THEME_H__INCLUDED

#include "UITypes.h"

namespace TNgine::UI
{
	// Every widget reads its look from the theme: restyle the whole UI in one place.
	struct Theme
	{
		// Neutral greys, small text and tight rows, like the editors everyone knows (Unreal, Unity).
		Color Text          = Color::Hex(0xD4D4D4);
		Color TextDim       = Color::Hex(0x8F8F8F);
		Color Accent        = Color::Hex(0x0070E0);
		Color AccentHover   = Color::Hex(0x1A88FA);
		Color AccentText    = Color::Hex(0xFFFFFF);

		Color Backdrop      = Color::Hex(0x151515);   // behind the panels: menu bar, tab strips, gaps
		Color WindowBg      = Color::Hex(0x242424);   // opaque: blending is linear, even 3% of a bright scene shows through
		Color WindowBorder  = Color::Hex(0x0C0C0C);
		Color TitleText     = Color::Hex(0xD4D4D4);
		Color Separator     = Color::Hex(0x181818);
		Color Header        = Color::Hex(0x2F2F2F);   // a section's title bar
		Color RowHover      = Color::Hex(0x323232);
		Color RowOdd        = Color::Hex(0x212121);   // every other row of a list

		Color Widget        = Color::Hex(0x3A3A3A);
		Color WidgetHover   = Color::Hex(0x525252);
		Color WidgetActive  = Color::Hex(0x2B2B2B);
		Color WidgetBorder  = Color::Hex(0x3A3A3A);
		Color Field         = Color::Hex(0x0F0F0F);   // what is typed in or dragged
		Color FieldBorder   = Color::Hex(0x383838);
		Color FieldHover    = Color::Hex(0x6A6A6A);   // its border under the mouse
		Color Knob          = Color::Hex(0xF2F2F2);

		float32 FontSize = 13.0f;
		float32 HeadingSize = 17.0f;
		float32 TitleSize = 13.0f;

		float32 WindowRadius = 5.0f;
		float32 WidgetRadius = 4.0f;
		float32 WindowPadding = 10.0f;
		float32 Spacing = 5.0f;
		float32 WidgetHeight = 24.0f;
		float32 TitleBarHeight = 30.0f;
		float32 BorderWidth = 1.0f;
		float32 LabelWidth = 0.38f;                   // of a property's row: its name, then its value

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
			t.Backdrop = Color::Hex(0xC9CDD4);
			t.Header = Color::Hex(0xE3E6EB);
			t.RowHover = Color::Hex(0xE6EAF1);
			t.RowOdd = Color::Hex(0xF0F2F5);
			t.Field = Color::Hex(0xFFFFFF);
			t.FieldBorder = Color::Hex(0xC4C9D2);
			t.FieldHover = Color::Hex(0x8A93A3);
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
