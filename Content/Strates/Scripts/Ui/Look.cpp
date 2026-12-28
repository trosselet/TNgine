#include "Look.h"

#include <algorithm>

using namespace TNgine;

namespace Craft
{
	void Dress(UI::Context& ui)
	{
		UI::Theme& theme = ui.GetTheme();
		// Chalk on dark wood: with a light window, the engine would darken every light letter we write.
		theme.Text = theme.TitleText = Chalk();
		theme.TextDim = UI::Color::Hex(0xC9B08E);
		theme.WindowBg = UI::Color::Hex(0x4A3128);
		theme.WindowBorder = Dark();
		theme.Accent = Coral();
		theme.AccentHover = Coral();
		theme.Field = UI::Color::Hex(0x4A3128);
		theme.FieldBorder = Dark();
		theme.FieldHover = Sand();
		theme.Widget = Shade();
		theme.WidgetHover = Paper();
		theme.WidgetActive = Shade();
		theme.WidgetBorder = Crease();
		theme.Knob = Chalk();
		theme.FontSize = 15.0f;
		theme.WindowRadius = theme.WidgetRadius = 0.0f;
		theme.BorderWidth = 2.0f;
		theme.WidgetHeight = 30.0f;
		theme.WindowShadow = { Dark(0.45f), { 3.0f, 3.0f }, 0.0f };
	}

	UI::BoxStyle Pinned(float anchorX, float anchorY)
	{
		UI::BoxStyle style;
		style.Floating = true;
		style.Anchor = style.Pivot = { anchorX, anchorY };
		return style;
	}

	UI::BoxStyle Block(float width, float height, UI::Color color)
	{
		UI::BoxStyle style;
		style.Width = UI::Size::Fixed(width);
		style.Height = UI::Size::Fixed(height);
		style.Background = color;
		return style;
	}

	void Fill(UI::Context& ui, std::string_view id, const UI::BoxStyle& style)
	{
		ui.BeginBox(id, style);
		ui.EndBox();
	}

	void Veil(UI::Context& ui, std::string_view id, float width, float height, UI::Color color)
	{
		UI::BoxStyle veil = Pinned(0.5f, 0.5f);
		veil.Width = UI::Size::Fixed(width);
		veil.Height = UI::Size::Fixed(height);
		veil.Background = color;
		Fill(ui, id, veil);
	}

	void BeginSheet(UI::Context& ui, std::string_view id, std::string_view title, float width, bool floating)
	{
		UI::BoxStyle frame = floating ? Pinned(0.5f, 0.5f) : UI::BoxStyle{};
		frame.Pad = { 6.0f, 0.0f, 6.0f, 6.0f };
		frame.Background = Wood();
		frame.BorderWidth = 2.0f;
		frame.BorderColor = Dark();
		frame.DropShadow = { Dark(0.40f), { 5.0f, 6.0f }, 0.0f };
		ui.BeginBox(id, frame);

		UI::BoxStyle head;   // its name, then the beds the game is named after
		head.Dir = UI::Direction::Row;
		head.Width = UI::Size::Grow();
		head.Height = UI::Size::Fixed(32.0f);
		head.CrossAlign = UI::Align::Center;
		head.Pad = UI::Padding::XY(8.0f, 0.0f);
		head.Gap = 12.0f;
		ui.BeginBox("nom", head);
		if (!title.empty()) ui.Text(title, 19.0f, Chalk());
		UI::BoxStyle beds;
		beds.Width = UI::Size::Grow();
		beds.Gap = 2.0f;
		ui.BeginBox("lits", beds);
		int bed = 0;
		for (const UI::Color color : { Coral(), Sand(), Teal() })
		{
			UI::BoxStyle line;
			line.Width = UI::Size::Grow();
			line.Height = UI::Size::Fixed(3.0f);
			line.Background = color;
			ui.PushID(bed++);
			Fill(ui, "lit", line);
			ui.PopID();
		}
		ui.EndBox();
		ui.EndBox();

		UI::BoxStyle paper;
		paper.Pad = UI::Padding::All(12.0f);
		paper.Gap = 6.0f;
		paper.Width = width > 0.0f ? UI::Size::Fixed(width + 24.0f) : UI::Size::Fit();
		paper.Background = Paper();
		paper.BorderWidth = 2.0f;
		paper.BorderColor = Dark();
		ui.BeginBox("feuille", paper);
	}

	void EndSheet(UI::Context& ui)
	{
		ui.EndBox();
		ui.EndBox();
	}

	bool Button(UI::Context& ui, std::string_view id, std::string_view text, bool possible, float width, Tone tone, float height)
	{
		const UI::Interaction now = ui.PeekInteraction(id);
		const bool down = possible && now.Held, over = possible && now.Hovered && !now.Held;
		UI::Color face = tone == Tone::Main ? UI::Color::Hex(0xC4573C) : tone == Tone::Danger ? UI::Color::Hex(0x9C3140) : UI::Color::Hex(0x84604A);
		if (over) face = UI::Color::Lerp(face, Sand(), 0.28f);
		if (!possible) face = UI::Color::Hex(0xB9A88A);

		UI::BoxStyle edge;   // darker, seen under the plank until it is pressed
		edge.Width = UI::Size::Fixed(width);
		edge.Height = UI::Size::Fixed(height);
		edge.Background = possible ? Dark() : UI::Color::Hex(0x8E7B60);
		edge.Pad = down ? UI::Padding{ 2.0f, 5.0f, 2.0f, 2.0f } : UI::Padding{ 2.0f, 2.0f, 2.0f, 5.0f };
		const bool clicked = ui.BeginButtonBox(id, edge).Clicked;
		UI::BoxStyle plank;
		plank.Width = plank.Height = UI::Size::Grow();
		plank.CrossAlign = UI::Align::Center;
		plank.MainJustify = UI::Justify::Center;
		plank.Background = face;
		ui.BeginBox("planche", plank);
		if (possible)
		{
			UI::BoxStyle light = Block(width - 4.0f, 2.0f, UI::Color::Lerp(face, Chalk(), 0.35f));
			light.Floating = true;
			Fill(ui, "jour", light);
		}
		ui.Text(text, std::min(17.0f, height * 0.5f), possible ? Chalk() : UI::Color::Hex(0x7A6850));
		ui.EndBox();
		ui.EndBox();
		return clicked && possible;
	}

	UI::BoxStyle Hollow(float size, bool chosen)
	{
		UI::BoxStyle style;
		style.Width = style.Height = UI::Size::Fixed(size);
		style.CrossAlign = UI::Align::Center;
		style.MainJustify = UI::Justify::Center;
		style.Background = chosen ? UI::Color::Hex(0xF8F0DC) : Shade();
		style.BorderWidth = chosen ? 3.0f : 2.0f;
		style.BorderColor = chosen ? Coral() : Crease();
		return style;
	}

	bool BeginSlot(UI::Context& ui, std::string_view id, float size, bool chosen)
	{
		UI::BoxStyle style = Hollow(size, chosen);
		if (!chosen && ui.PeekInteraction(id).Hovered) { style.BorderColor = Ink(); style.Background = Paper(); }
		return ui.BeginButtonBox(id, style).Clicked;
	}

	bool Beds(UI::Context& ui, std::string_view id, int& value, int count, int least)
	{
		constexpr float kWide = 16.0f, kGap = 2.0f;
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		ui.BeginBox(id, row);
		bool changed = false;
		for (int i = 1; i <= count; ++i)
		{
			ui.PushID(i);
			const bool over = ui.PeekInteraction("lit").Hovered;
			UI::BoxStyle touch;   // no gap between two of them for the mouse
			touch.Width = UI::Size::Fixed(kWide + kGap);
			touch.Height = UI::Size::Fixed(24.0f);
			touch.MainJustify = UI::Justify::Center;
			const UI::Interaction hand = ui.BeginButtonBox("lit", touch);
			UI::BoxStyle bed = Block(kWide, 18.0f, i <= value ? (over ? Sand() : Coral()) : over ? Paper() : Shade());
			bed.BorderWidth = 2.0f;
			bed.BorderColor = i <= value ? Ink() : Crease();
			Fill(ui, "dessin", bed);
			ui.EndBox();
			ui.PopID();
			if (!hand.Pressed) continue;
			const int wanted = std::max(least, i == value && i == 1 ? 0 : i);   // the first one again: nothing
			changed = wanted != value;
			value = wanted;
		}
		ui.EndBox();
		return changed;
	}

	void Say(UI::Context& ui, std::string_view text, float size, UI::Color color)
	{
		ui.BeginBox("", {});
		ui.Text(text, size, color.WithAlpha(0.0f));   // its place
		for (const bool shadow : { true, false })
		{
			UI::BoxStyle style;
			style.Floating = true;
			if (shadow) style.Offset = { 1.5f, 2.0f };
			ui.BeginBox("", style);
			ui.Text(text, size, shadow ? Dark(0.85f * color.A) : color);
			ui.EndBox();
		}
		ui.EndBox();
	}

	void Dots(UI::Context& ui, std::string_view id, std::span<const std::string_view> rows, float square, std::span<const Ink1> colors)
	{
		ui.BeginBox(id, {});
		for (const std::string_view row : rows)
		{
			UI::BoxStyle line;
			line.Dir = UI::Direction::Row;
			line.Height = UI::Size::Fixed(square);
			ui.BeginBox("", line);
			for (std::size_t i = 0; i < row.size();)
			{
				const std::size_t from = i;
				while (i < row.size() && row[i] == row[from]) ++i;
				const auto it = std::find_if(colors.begin(), colors.end(), [&](const Ink1& one) { return one.Letter == row[from]; });
				Fill(ui, "", Block(square * float(i - from), square, it == colors.end() ? UI::Color{ 0.0f, 0.0f, 0.0f, 0.0f } : it->Color));
			}
			ui.EndBox();
		}
		ui.EndBox();
	}
}
