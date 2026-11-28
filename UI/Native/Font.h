#ifndef UI_FONT_H__INCLUDED
#define UI_FONT_H__INCLUDED

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <RHI/RHI.h>
#include "UITypes.h"

namespace TNgine::UI
{
	struct Glyph
	{
		float32 Advance = 0.0f;   // at the base size, in pixels
		float32 OffsetX = 0.0f;   // quad offset from the pen position (baseline)
		float32 OffsetY = 0.0f;
		float32 Width = 0.0f;     // quad size (includes the SDF padding)
		float32 Height = 0.0f;
		float32 U0 = 0.0f, V0 = 0.0f, U1 = 0.0f, V1 = 0.0f;
		bool Visible = false;
	};

	struct TextLine
	{
		size_t Begin = 0;   // byte range in the source string
		size_t End = 0;
		float32 Width = 0.0f;
	};

	// TrueType font baked once into a signed distance field atlas: sharp at any size,
	// one texture, outlines/glow possible in the shader.
	class Font
	{
	public:
		// Size the atlas is baked at; any display size is derived from it.
		static constexpr float32 kBaseSize = 40.0f;
		// Distance field spread in atlas pixels on each side of the outline.
		static constexpr int kSdfPadding = 6;
		// Atlas value that marks the outline (0..255).
		static constexpr int kOnEdgeValue = 180;

		Font() = default;
		~Font();

		Font(const Font&) = delete;
		Font& operator=(const Font&) = delete;

		// ttf: whole font file. Bakes ASCII + Latin-1 + a few symbols.
		bool Load(RHIDevice& device, std::vector<byte> ttf, const std::string& debugName);

		// Tries Fonts://Default.ttf, then common system fonts.
		bool LoadDefault(RHIDevice& device);

		bool IsValid() const { return m_Atlas != nullptr; }

		const Glyph& GetGlyph(uint32 codepoint) const;
		bool HasGlyph(uint32 codepoint) const { return m_Glyphs.find(codepoint) != m_Glyphs.end(); }
		float32 GetKerning(uint32 left, uint32 right) const;

		// Metrics for a display size in pixels.
		float32 GetLineHeight(float32 size) const { return m_LineHeight * (size / kBaseSize); }
		float32 GetAscent(float32 size) const { return m_Ascent * (size / kBaseSize); }

		Vec2 MeasureText(std::string_view text, float32 size, float32 wrapWidth = 0.0f) const;

		// Splits text into lines (explicit '\n' and, if wrapWidth > 0, word wrapping).
		void BreakLines(std::string_view text, float32 size, float32 wrapWidth, std::vector<TextLine>& lines) const;

		uint32 GetAtlasIndex() const { return m_Atlas ? m_Atlas->GetBindlessIndex() : 0; }
		const std::string& GetName() const { return m_Name; }

		// UTF-8 decoding helper: returns the code point and advances `i`.
		static uint32 DecodeUtf8(std::string_view text, size_t& i);

	private:
		std::vector<byte> m_FontData;
		void* m_FontInfo = nullptr; // stbtt_fontinfo
		float32 m_Scale = 1.0f;     // font units -> base size pixels

		std::unordered_map<uint32, Glyph> m_Glyphs;
		mutable std::unordered_map<uint64, float32> m_KerningCache;
		Glyph m_Fallback;

		float32 m_Ascent = 0.0f;
		float32 m_LineHeight = 0.0f;

		Ref<RHITexture> m_Atlas;
		std::string m_Name;
	};
}

#endif // !UI_FONT_H__INCLUDED
