#include "DrawList.h"

#include <cmath>
#include "Font.h"

using namespace TNgine;
using namespace TNgine::UI;

void DrawList::Reset(float32 scale, Vec2 framebufferSize)
{
	m_Scale = scale;
	m_FramebufferSize = framebufferSize;
	m_Vertices.clear();
	m_Indices.clear();
	m_Commands.clear();
	m_ClipStack.clear();
	m_ClipStack.push_back({ 0.0f, 0.0f, framebufferSize.X, framebufferSize.Y });
	BeginCommand();
}

void DrawList::BeginCommand(bool live)
{
	// Reuse the last command if it is still empty.
	if (!m_Commands.empty() && m_Commands.back().IndexCount == 0)
	{
		m_Commands.back().Clip = m_ClipStack.back();
		m_Commands.back().IndexOffset = static_cast<uint32>(m_Indices.size());
		m_Commands.back().Live = live;
		return;
	}

	UIDrawCmd cmd;
	cmd.Clip = m_ClipStack.back();
	cmd.IndexOffset = static_cast<uint32>(m_Indices.size());
	cmd.Live = live;
	m_Commands.push_back(cmd);
}

void DrawList::PushClip(const Rect& rect)
{
	const Rect pixels{ rect.X * m_Scale, rect.Y * m_Scale, rect.W * m_Scale, rect.H * m_Scale };
	m_ClipStack.push_back(pixels.Intersect(m_ClipStack.back()));
	BeginCommand();
}

void DrawList::PopClip()
{
	if (m_ClipStack.size() > 1)
	{
		m_ClipStack.pop_back();
		BeginCommand();
	}
}

void DrawList::AddQuad(float32 x0, float32 y0, float32 x1, float32 y1, float32 u0, float32 v0, float32 u1, float32 v1,
	const float32 shape[4], Vec2 center, uint32 fill, uint32 border, uint32 texture, ShapeMode mode)
{
	const uint32 base = static_cast<uint32>(m_Vertices.size());

	auto vertex = [&](float32 x, float32 y, float32 u, float32 v)
	{
		UIVertex out{};
		out.Pos[0] = x;
		out.Pos[1] = y;
		out.UV[0] = u;
		out.UV[1] = v;
		out.Local[0] = x - center.X;
		out.Local[1] = y - center.Y;
		out.Shape[0] = shape[0];
		out.Shape[1] = shape[1];
		out.Shape[2] = shape[2];
		out.Shape[3] = shape[3];
		out.Fill = fill;
		out.Border = border;
		out.Texture = texture;
		out.Mode = static_cast<uint32>(mode);
		m_Vertices.push_back(out);
	};

	vertex(x0, y0, u0, v0);
	vertex(x1, y0, u1, v0);
	vertex(x1, y1, u1, v1);
	vertex(x0, y1, u0, v1);

	m_Indices.insert(m_Indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
	m_Commands.back().IndexCount += 6;
}

void DrawList::AddRect(const Rect& rect, const Color& fill, float32 radius, float32 borderWidth, const Color& border)
{
	if (!fill.IsVisible() && (borderWidth <= 0.0f || !border.IsVisible()))
	{
		return;
	}

	const float32 s = m_Scale;
	const float32 x0 = rect.X * s, y0 = rect.Y * s, x1 = rect.Right() * s, y1 = rect.Bottom() * s;
	// One extra pixel so the anti-aliased edge is not cut by the quad.
	const float32 pad = 1.0f;
	const float32 shape[4] = { (x1 - x0) * 0.5f, (y1 - y0) * 0.5f, radius * s, borderWidth * s };
	const Vec2 center{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f };

	AddQuad(x0 - pad, y0 - pad, x1 + pad, y1 + pad, 0, 0, 0, 0, shape, center, fill.Pack(), border.Pack(), 0, ShapeMode::Box);
}

void DrawList::AddLine(Vec2 from, Vec2 to, float32 width, const Color& color)
{
	if (width <= 0.0f || !color.IsVisible()) return;
	const Vec2 a{ from.X * m_Scale, from.Y * m_Scale }, b{ to.X * m_Scale, to.Y * m_Scale };
	const float32 dx = b.X - a.X, dy = b.Y - a.Y;
	const float32 length = std::sqrt(dx * dx + dy * dy);
	const Vec2 along = length > 1e-4f ? Vec2{ dx / length, dy / length } : Vec2{ 1.0f, 0.0f };
	const Vec2 center{ (a.X + b.X) * 0.5f, (a.Y + b.Y) * 0.5f };
	// A rounded box in the line's own axes (Local), placed turned on the screen.
	const float32 radius = std::max(width * m_Scale * 0.5f, 0.5f);
	const float32 shape[4] = { length * 0.5f + radius, radius, radius, 0.0f };
	const float32 pad = 1.0f;
	const size_t first = m_Vertices.size();
	AddQuad(center.X - shape[0] - pad, center.Y - radius - pad, center.X + shape[0] + pad, center.Y + radius + pad, 0, 0, 0, 0, shape, center, color.Pack(), 0, 0, ShapeMode::Box);
	for (size_t i = first; i < m_Vertices.size(); ++i)
	{
		UIVertex& v = m_Vertices[i];
		v.Pos[0] = center.X + v.Local[0] * along.X - v.Local[1] * along.Y;
		v.Pos[1] = center.Y + v.Local[0] * along.Y + v.Local[1] * along.X;
	}
}

void DrawList::AddIcon(const Rect& rect, Icon icon, const Color& color, float32 stroke)
{
	if (icon == Icon::None || !color.IsVisible())
	{
		return;
	}

	const float32 s = m_Scale;
	const float32 half = std::min(rect.W, rect.H) * 0.5f * s;
	const Vec2 center{ (rect.X + rect.W * 0.5f) * s, (rect.Y + rect.H * 0.5f) * s };
	const float32 pad = 1.0f;
	const float32 shape[4] = { half, half, 0.0f, std::max(1.0f, stroke * s) };
	AddQuad(center.X - half - pad, center.Y - half - pad, center.X + half + pad, center.Y + half + pad, 0, 0, 0, 0,
		shape, center, color.Pack(), 0, static_cast<uint32>(icon), ShapeMode::Icon);
}

void DrawList::AddShadow(const Rect& rect, float32 radius, const Shadow& shadow)
{
	if (!shadow.Tint.IsVisible())
	{
		return;
	}

	const float32 s = m_Scale;
	const float32 blur = std::max(1.0f, shadow.Blur * s);
	const float32 x0 = (rect.X + shadow.Offset.X) * s, y0 = (rect.Y + shadow.Offset.Y) * s;
	const float32 x1 = x0 + rect.W * s, y1 = y0 + rect.H * s;
	const float32 shape[4] = { (x1 - x0) * 0.5f, (y1 - y0) * 0.5f, radius * s, blur };
	const Vec2 center{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f };

	AddQuad(x0 - blur, y0 - blur, x1 + blur, y1 + blur, 0, 0, 0, 0, shape, center, shadow.Tint.Pack(), 0, 0, ShapeMode::Shadow);
}

void DrawList::AddImage(const Rect& rect, uint32 texture, const Color& tint, float32 radius, Vec2 uv0, Vec2 uv1, bool live)
{
	if (live)
	{
		// A command of its own, then back to an ordinary one for what follows.
		BeginCommand(true);
		AddImage(rect, texture, tint, radius, uv0, uv1, false);
		BeginCommand(false);
		return;
	}
	const float32 s = m_Scale;
	const float32 x0 = rect.X * s, y0 = rect.Y * s, x1 = rect.Right() * s, y1 = rect.Bottom() * s;
	const float32 shape[4] = { (x1 - x0) * 0.5f, (y1 - y0) * 0.5f, radius * s, 0.0f };
	const Vec2 center{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f };

	AddQuad(x0, y0, x1, y1, uv0.X, uv0.Y, uv1.X, uv1.Y, shape, center, tint.Pack(), 0, texture, ShapeMode::Image);
}

void DrawList::AddText(const Font& font, std::string_view text, Vec2 position, float32 size, const Color& color, float32 wrapWidth)
{
	if (!font.IsValid() || text.empty() || !color.IsVisible())
	{
		return;
	}

	std::vector<TextLine> lines;
	font.BreakLines(text, size, wrapWidth, lines);

	const float32 s = m_Scale;
	const float32 pixelSize = size * s;
	const float32 glyphScale = pixelSize / Font::kBaseSize;
	const float32 lineHeight = font.GetLineHeight(pixelSize);
	const uint32 packed = color.Pack();
	const uint32 atlas = font.GetAtlasIndex();
	const float32 shape[4] = { 0, 0, 0, 0 };

	// Snap the baseline to whole pixels: crisper text.
	float32 baseline = std::round(position.Y * s + font.GetAscent(pixelSize));

	for (const TextLine& line : lines)
	{
		float32 penX = std::round(position.X * s);
		uint32 previous = 0;

		size_t i = line.Begin;
		while (i < line.End)
		{
			const uint32 cp = Font::DecodeUtf8(text, i);
			const Glyph& glyph = font.GetGlyph(cp);

			if (previous)
			{
				penX += font.GetKerning(previous, cp) * glyphScale;
			}

			if (glyph.Visible)
			{
				const float32 x0 = penX + glyph.OffsetX * glyphScale;
				const float32 y0 = baseline + glyph.OffsetY * glyphScale;
				const float32 x1 = x0 + glyph.Width * glyphScale;
				const float32 y1 = y0 + glyph.Height * glyphScale;
				AddQuad(x0, y0, x1, y1, glyph.U0, glyph.V0, glyph.U1, glyph.V1, shape, { x0, y0 }, packed, 0, atlas, ShapeMode::Text);
			}

			penX += glyph.Advance * glyphScale;
			previous = cp;
		}

		baseline += lineHeight;
	}
}
