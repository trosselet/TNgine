#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>

#include <UI/Native/UIContext.h>

// How the interface of Strates looks: sheets of paper in wooden frames, square corners, dark ink; over the
// world, bare chalk letters with their shadow. Everything the game shows is made of these few pieces.
namespace Craft
{
	namespace UI = TNgine::UI;

	// ---- Colours ----
	inline UI::Color Ink(float alpha = 1.0f) { return UI::Color::Hex(0x3A2A26, alpha); }        // on paper
	inline UI::Color Faded() { return UI::Color::Hex(0x75604F); }
	inline UI::Color Chalk(float alpha = 1.0f) { return UI::Color::Hex(0xFFF6E2, alpha); }      // on wood and on the world
	inline UI::Color Paper(float alpha = 1.0f) { return UI::Color::Hex(0xEADFC6, alpha); }
	inline UI::Color Shade() { return UI::Color::Hex(0xD3C2A0); }                                // hollows in the paper
	inline UI::Color Crease() { return UI::Color::Hex(0xA98F6B); }
	inline UI::Color Wood(float alpha = 1.0f) { return UI::Color::Hex(0x6B4837, alpha); }
	inline UI::Color Dark(float alpha = 1.0f) { return UI::Color::Hex(0x2C1D1A, alpha); }
	inline UI::Color Coral(float alpha = 1.0f) { return UI::Color::Hex(0xC9503A, alpha); }
	inline UI::Color Sand(float alpha = 1.0f) { return UI::Color::Hex(0xF0B354, alpha); }
	inline UI::Color Teal(float alpha = 1.0f) { return UI::Color::Hex(0x2B7A7C, alpha); }
	inline UI::Color Leaf(float alpha = 1.0f) { return UI::Color::Hex(0x3F7D46, alpha); }

	// What the engine draws by itself (tooltips, text fields).
	void Dress(UI::Context& ui);

	// ---- Places ----
	UI::BoxStyle Pinned(float anchorX, float anchorY);
	UI::BoxStyle Block(float width, float height, UI::Color color);
	void Fill(UI::Context& ui, std::string_view id, const UI::BoxStyle& style);   // an empty box
	void Veil(UI::Context& ui, std::string_view id, float width, float height, UI::Color color);

	// ---- Pieces ----
	// A sheet of paper in its frame, its name on the wood. `width`: of what is inside; 0: as wide as it needs.
	void BeginSheet(UI::Context& ui, std::string_view id, std::string_view title, float width = 0.0f, bool floating = false);
	void EndSheet(UI::Context& ui);

	enum class Tone { Main, Plain, Danger };
	// A plank one can press: it goes down. True when it was clicked and could be.
	bool Button(UI::Context& ui, std::string_view id, std::string_view text, bool possible = true, float width = 230.0f, Tone tone = Tone::Main, float height = 34.0f);

	// The hollow an item lies in. Close with EndBox().
	UI::BoxStyle Hollow(float size, bool chosen);
	bool BeginSlot(UI::Context& ui, std::string_view id, float size, bool chosen = false);

	// A row of beds one clicks: how much of something. `value`: 0 (none) to `count`.
	bool Beds(UI::Context& ui, std::string_view id, int& value, int count, int least = 0);

	// Letters over the world: chalk, and their shadow.
	void Say(UI::Context& ui, std::string_view text, float size, UI::Color color);

	// A small picture, one square for each letter found in `colors`.
	struct Ink1 { char Letter; UI::Color Color; };
	void Dots(UI::Context& ui, std::string_view id, std::span<const std::string_view> rows, float square, std::span<const Ink1> colors);
}
