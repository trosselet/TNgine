#ifndef UI_TYPES_H__INCLUDED
#define UI_TYPES_H__INCLUDED

#include <algorithm>
#include <cmath>
#include <Core/PrimitivesTypes.h>

namespace TNgine::UI
{
	struct Vec2
	{
		float32 X = 0.0f;
		float32 Y = 0.0f;

		constexpr Vec2() = default;
		constexpr Vec2(float32 x, float32 y) : X(x), Y(y) {}

		constexpr Vec2 operator+(Vec2 o) const { return { X + o.X, Y + o.Y }; }
		constexpr Vec2 operator-(Vec2 o) const { return { X - o.X, Y - o.Y }; }
		constexpr Vec2 operator*(float32 s) const { return { X * s, Y * s }; }
	};

	struct Rect
	{
		float32 X = 0.0f;
		float32 Y = 0.0f;
		float32 W = 0.0f;
		float32 H = 0.0f;

		constexpr bool Contains(Vec2 p) const { return p.X >= X && p.Y >= Y && p.X < X + W && p.Y < Y + H; }
		constexpr float32 Right() const { return X + W; }
		constexpr float32 Bottom() const { return Y + H; }
		constexpr Vec2 Center() const { return { X + W * 0.5f, Y + H * 0.5f }; }

		Rect Intersect(const Rect& o) const
		{
			const float32 x0 = std::max(X, o.X);
			const float32 y0 = std::max(Y, o.Y);
			const float32 x1 = std::min(Right(), o.Right());
			const float32 y1 = std::min(Bottom(), o.Bottom());
			return { x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0) };
		}
	};

	// sRGB colour, 0..1 (converted to linear on the GPU when the back buffer is sRGB).
	struct Color
	{
		float32 R = 1.0f;
		float32 G = 1.0f;
		float32 B = 1.0f;
		float32 A = 1.0f;

		constexpr Color() = default;
		constexpr Color(float32 r, float32 g, float32 b, float32 a = 1.0f) : R(r), G(g), B(b), A(a) {}

		// 0xRRGGBB or 0xRRGGBBAA style helpers.
		static constexpr Color Hex(uint32 rgb, float32 alpha = 1.0f)
		{
			return { ((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha };
		}

		constexpr Color WithAlpha(float32 a) const { return { R, G, B, a }; }

		constexpr bool IsVisible() const { return A > 0.001f; }

		uint32 Pack() const
		{
			auto c = [](float32 v) { return static_cast<uint32>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
			return c(R) | (c(G) << 8) | (c(B) << 16) | (c(A) << 24);
		}

		static Color Lerp(const Color& a, const Color& b, float32 t)
		{
			return { a.R + (b.R - a.R) * t, a.G + (b.G - a.G) * t, a.B + (b.B - a.B) * t, a.A + (b.A - a.A) * t };
		}
	};

	// Vector icons drawn by the UI shader (crisp at any size and DPI, no font glyph needed).
	enum class Icon : uint32
	{
		None = 0,
		ChevronRight, ChevronDown, ChevronLeft, ChevronUp,   // strokes: folds, submenus, steppers
		CaretRight, CaretDown,                               // filled triangles: tree folds
		Close, Check, Plus, Minus, Search, Dot,
		// Tools and kinds of things (the order is ui.frag's).
		Save, Undo, Redo, Play, Pause, Stop, Step, Move, Rotate, Scale,
		Globe, Axes, Gear, Folder, File, Eye, EyeOff, Cube, Bulb, Sun,
		Camera, Person, Code, Speaker, Sparkles, Grid, Magnet, Filter, More, Mountain,
		Wave, Picture, Sphere, Film, Letter, Target, Maximize, Refresh, Trash, Menu,
		Link, Hammer, Terminal, Gamepad, Chart, Cursor, Curve,
	};

	// ---- Layout description ----

	enum class Direction : uint8
	{
		Row,      // children left to right
		Column    // children top to bottom
	};

	enum class Align : uint8
	{
		Start,
		Center,
		End,
		Stretch       // cross axis only: fill the parent
	};

	enum class Justify : uint8
	{
		Start,
		Center,
		End,
		SpaceBetween
	};

	enum class SizeMode : uint8
	{
		Fit,        // shrink-wrap the content
		Fixed,      // exact value
		Grow,       // share the parent's remaining space (Value = weight)
		Percent     // fraction of the parent's content size (Value = 0..1)
	};

	struct Size
	{
		SizeMode Mode = SizeMode::Fit;
		float32 Value = 0.0f;
		float32 Min = 0.0f;
		float32 Max = 1e9f;

		static constexpr Size Fit() { return { SizeMode::Fit, 0.0f }; }
		static constexpr Size Fixed(float32 v) { return { SizeMode::Fixed, v }; }
		static constexpr Size Grow(float32 weight = 1.0f) { return { SizeMode::Grow, weight }; }
		static constexpr Size Percent(float32 fraction) { return { SizeMode::Percent, fraction }; }
	};

	struct Padding
	{
		float32 Left = 0.0f;
		float32 Top = 0.0f;
		float32 Right = 0.0f;
		float32 Bottom = 0.0f;

		static constexpr Padding All(float32 v) { return { v, v, v, v }; }
		static constexpr Padding XY(float32 x, float32 y) { return { x, y, x, y }; }

		constexpr float32 Horizontal() const { return Left + Right; }
		constexpr float32 Vertical() const { return Top + Bottom; }
	};

	struct Shadow
	{
		Color Tint = { 0.0f, 0.0f, 0.0f, 0.0f };
		Vec2 Offset = { 0.0f, 4.0f };
		float32 Blur = 12.0f;
	};

	// Visual + layout properties of a box. Every widget is a box.
	struct BoxStyle
	{
		Direction Dir = Direction::Column;
		Size Width = Size::Fit();
		Size Height = Size::Fit();
		Padding Pad;
		float32 Gap = 0.0f;
		Align CrossAlign = Align::Start;      // children on the cross axis
		Justify MainJustify = Justify::Start; // children on the main axis

		Color Background = { 0.0f, 0.0f, 0.0f, 0.0f };
		Color BorderColor = { 0.0f, 0.0f, 0.0f, 0.0f };
		float32 BorderWidth = 0.0f;
		float32 Radius = 0.0f;
		Shadow DropShadow;

		bool ClipChildren = false;   // overflow hidden
		bool ScrollY = false;        // vertical scrolling (implies clipping)
		bool MouseHole = false;      // a view of the 3D scene: the mouse over it is not the UI's, whatever is behind (but what is inside is)

		// Floating boxes leave the parent's flow and are placed relative to it:
		// position = parent content origin + Anchor * parent content size - Pivot * own size + Offset.
		// Examples: HUD corner (Anchor = Pivot = {1, 0}), centred popup ({0.5, 0.5}), slider knob.
		bool Floating = false;
		Vec2 Anchor = { 0.0f, 0.0f };
		Vec2 Pivot = { 0.0f, 0.0f };
		Vec2 Offset = { 0.0f, 0.0f };
	};

	inline float32 Clamp01(float32 v) { return std::clamp(v, 0.0f, 1.0f); }
}

#endif // !UI_TYPES_H__INCLUDED
