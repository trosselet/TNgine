#ifndef UI_DRAW_LIST_H__INCLUDED
#define UI_DRAW_LIST_H__INCLUDED

#include <string_view>
#include <vector>

#include "UITypes.h"

namespace TNgine::UI
{
	class Font;

	enum class ShapeMode : uint32
	{
		Box = 0,     // rounded rectangle, optional border (analytic SDF, always anti-aliased)
		Image = 1,   // textured rounded rectangle
		Text = 2,    // SDF glyph
		Shadow = 3,  // blurred rounded rectangle
		Icon = 4     // vector icon (UI::Icon in the texture field)
	};

	// One vertex format for every primitive: the fragment shader evaluates shapes
	// analytically, so a whole UI is a handful of draw calls (one per clip rect).
	struct UIVertex
	{
		float32 Pos[2];      // pixels
		float32 UV[2];
		float32 Local[2];    // pixels, relative to the shape centre
		float32 Shape[4];    // half width, half height, corner radius, border width (shadow: blur)
		uint32 Fill;         // RGBA8 sRGB
		uint32 Border;       // RGBA8 sRGB
		uint32 Texture;      // bindless index
		uint32 Mode;         // ShapeMode
	};

	struct UIDrawCmd
	{
		Rect Clip;           // pixels
		uint32 IndexOffset = 0;
		uint32 IndexCount = 0;
		bool Live = false;   // a live image (a texture redrawn every frame): never kept in the UI cache
	};

	// Geometry for one frame. Inputs are in UI units, converted to pixels with Scale.
	class DrawList
	{
	public:
		void Reset(float32 scale, Vec2 framebufferSize);

		void PushClip(const Rect& rect);   // UI units, intersected with the current clip
		void PopClip();

		void AddRect(const Rect& rect, const Color& fill, float32 radius = 0.0f, float32 borderWidth = 0.0f, const Color& border = {});
		void AddShadow(const Rect& rect, float32 radius, const Shadow& shadow);
		// live: the texture changes every frame (a viewport, a game view): drawn in a command of its
		// own, so the UI renderer can keep everything else cached.
		void AddImage(const Rect& rect, uint32 texture, const Color& tint = {}, float32 radius = 0.0f, Vec2 uv0 = { 0, 0 }, Vec2 uv1 = { 1, 1 }, bool live = false);
		// A vector icon in the square centred in `rect`; stroke in UI units.
		void AddIcon(const Rect& rect, Icon icon, const Color& color, float32 stroke = 1.6f);
		// A straight line with round ends, any direction (UI units).
		void AddLine(Vec2 from, Vec2 to, float32 width, const Color& color);
		// `position` is the top-left of the first line.
		void AddText(const Font& font, std::string_view text, Vec2 position, float32 size, const Color& color, float32 wrapWidth = 0.0f);

		const std::vector<UIVertex>& GetVertices() const { return m_Vertices; }
		const std::vector<uint32>& GetIndices() const { return m_Indices; }
		const std::vector<UIDrawCmd>& GetCommands() const { return m_Commands; }
		Vec2 GetFramebufferSize() const { return m_FramebufferSize; }

	private:
		void AddQuad(float32 x0, float32 y0, float32 x1, float32 y1, float32 u0, float32 v0, float32 u1, float32 v1,
			const float32 shape[4], Vec2 center, uint32 fill, uint32 border, uint32 texture, ShapeMode mode);
		void BeginCommand(bool live = false);

	private:
		float32 m_Scale = 1.0f;
		Vec2 m_FramebufferSize;
		std::vector<UIVertex> m_Vertices;
		std::vector<uint32> m_Indices;
		std::vector<UIDrawCmd> m_Commands;
		std::vector<Rect> m_ClipStack;   // pixels
	};
}

#endif // !UI_DRAW_LIST_H__INCLUDED
