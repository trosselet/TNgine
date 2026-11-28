#include "Font.h"

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Platform/OS/PlatformUtils.h>

#include <cstring>
#include <filesystem>
#include <fstream>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include <stb_truetype.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace TNgine::UI
{
	namespace
	{
		// Characters baked into the atlas.
		std::vector<uint32> GetCharacterSet()
		{
			std::vector<uint32> set;
			for (uint32 c = 32; c < 127; ++c) set.push_back(c);
			for (uint32 c = 160; c < 256; ++c) set.push_back(c);
			// Typographic extras: … € • ← → ↑ ↓ ✓ ✕ — ‘ ’ “ ”
			for (uint32 c : { 0x2026u, 0x20ACu, 0x2022u, 0x2190u, 0x2192u, 0x2191u, 0x2193u, 0x2713u, 0x2715u, 0x2014u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du })
				set.push_back(c);
			return set;
		}

		bool ReadFile(const std::filesystem::path& path, std::vector<byte>& out)
		{
			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file)
			{
				return false;
			}
			out.resize(static_cast<size_t>(file.tellg()));
			file.seekg(0);
			file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
			return static_cast<bool>(file);
		}

		std::vector<std::filesystem::path> GetSystemFontCandidates()
		{
			std::vector<std::filesystem::path> paths;
#if defined(TNGINE_OS_WINDOWS)
			std::string windir = Platform::GetEnv("WINDIR");
			if (windir.empty()) windir = "C:/Windows";
			for (const char* name : { "segoeui.ttf", "arial.ttf", "tahoma.ttf", "verdana.ttf" })
				paths.push_back(std::filesystem::path(windir) / "Fonts" / name);
#elif defined(TNGINE_OS_MAC)
			for (const char* p : { "/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf",
				"/System/Library/Fonts/Helvetica.ttc", "/System/Library/Fonts/Geneva.ttf" })
				paths.emplace_back(p);
#else
			for (const char* p : { "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
				"/usr/share/fonts/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
				"/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
				"/usr/share/fonts/noto/NotoSans-Regular.ttf" })
				paths.emplace_back(p);
#endif
			return paths;
		}
	}
}

using namespace TNgine;
using namespace TNgine::UI;

Font::~Font()
{
	delete static_cast<stbtt_fontinfo*>(m_FontInfo);
}

uint32 Font::DecodeUtf8(std::string_view text, size_t& i)
{
	const auto byteAt = [&](size_t k) { return static_cast<unsigned char>(text[k]); };
	const unsigned char c = byteAt(i);

	if (c < 0x80)
	{
		++i;
		return c;
	}

	int extra = 0;
	uint32 cp = 0;
	if ((c & 0xE0) == 0xC0)      { extra = 1; cp = c & 0x1F; }
	else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
	else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
	else                         { ++i; return 0xFFFD; }

	if (i + extra >= text.size())   // truncated sequence
	{
		i = text.size();
		return 0xFFFD;
	}

	for (int k = 1; k <= extra; ++k)
	{
		const unsigned char cc = byteAt(i + k);
		if ((cc & 0xC0) != 0x80)
		{
			i += k;
			return 0xFFFD;
		}
		cp = (cp << 6) | (cc & 0x3F);
	}

	i += extra + 1;
	return cp;
}

bool Font::LoadDefault(RHIDevice& device)
{
	std::vector<byte> data;

	if (FileSystem::VirtualFileSystem::Instance().ReadAll("Fonts://Default.ttf", data))
	{
		return Load(device, std::move(data), "Fonts://Default.ttf");
	}

	for (const std::filesystem::path& path : GetSystemFontCandidates())
	{
		if (ReadFile(path, data))
		{
			return Load(device, std::move(data), path.filename().generic_string());
		}
	}

	CLOG_ERROR("[UI] no font found: add Content/Assets/Fonts/Default.ttf");
	return false;
}

bool Font::Load(RHIDevice& device, std::vector<byte> ttf, const std::string& debugName)
{
	m_FontData = std::move(ttf);
	m_Name = debugName;

	auto* info = new stbtt_fontinfo();
	m_FontInfo = info;

	const int offset = stbtt_GetFontOffsetForIndex(m_FontData.data(), 0); // .ttc collections: first face
	if (offset < 0 || !stbtt_InitFont(info, m_FontData.data(), offset))
	{
		CLOG_ERROR("[UI] '{}' is not a valid TrueType font", debugName);
		return false;
	}

	m_Scale = stbtt_ScaleForPixelHeight(info, kBaseSize);

	int ascent = 0, descent = 0, lineGap = 0;
	stbtt_GetFontVMetrics(info, &ascent, &descent, &lineGap);
	m_Ascent = ascent * m_Scale;
	m_LineHeight = (ascent - descent + lineGap) * m_Scale;

	// ---- Rasterize every glyph as an SDF ----
	struct Baked
	{
		uint32 Codepoint;
		unsigned char* Pixels;
		int W, H, XOff, YOff;
	};

	std::vector<Baked> baked;
	const float32 pixelDistScale = static_cast<float32>(kOnEdgeValue) / static_cast<float32>(kSdfPadding);

	for (uint32 cp : GetCharacterSet())
	{
		if (cp != ' ' && stbtt_FindGlyphIndex(info, static_cast<int>(cp)) == 0)
		{
			continue; // not in this font
		}

		int advance = 0, lsb = 0;
		stbtt_GetCodepointHMetrics(info, static_cast<int>(cp), &advance, &lsb);

		Glyph glyph;
		glyph.Advance = advance * m_Scale;

		int w = 0, h = 0, xoff = 0, yoff = 0;
		unsigned char* sdf = stbtt_GetCodepointSDF(info, m_Scale, static_cast<int>(cp), kSdfPadding,
			static_cast<unsigned char>(kOnEdgeValue), pixelDistScale, &w, &h, &xoff, &yoff);

		if (sdf && w > 0 && h > 0)
		{
			glyph.Visible = true;
			glyph.OffsetX = static_cast<float32>(xoff);
			glyph.OffsetY = static_cast<float32>(yoff);
			glyph.Width = static_cast<float32>(w);
			glyph.Height = static_cast<float32>(h);
			baked.push_back({ cp, sdf, w, h, xoff, yoff });
		}
		else if (sdf)
		{
			stbtt_FreeSDF(sdf, nullptr);
		}

		m_Glyphs[cp] = glyph;
	}

	// ---- Shelf packing ----
	constexpr int kAtlasWidth = 1024;
	constexpr int kGap = 1;

	std::sort(baked.begin(), baked.end(), [](const Baked& a, const Baked& b) { return a.H > b.H; });

	struct Placement { int X, Y; };
	std::vector<Placement> placements(baked.size());

	int x = kGap, y = kGap, shelfHeight = 0;
	for (size_t i = 0; i < baked.size(); ++i)
	{
		if (x + baked[i].W + kGap > kAtlasWidth)
		{
			x = kGap;
			y += shelfHeight + kGap;
			shelfHeight = 0;
		}
		placements[i] = { x, y };
		x += baked[i].W + kGap;
		shelfHeight = std::max(shelfHeight, baked[i].H);
	}

	int atlasHeight = 64;
	while (atlasHeight < y + shelfHeight + kGap)
	{
		atlasHeight *= 2;
	}

	std::vector<byte> atlas(static_cast<size_t>(kAtlasWidth) * atlasHeight, 0);

	for (size_t i = 0; i < baked.size(); ++i)
	{
		const Baked& b = baked[i];
		const Placement& p = placements[i];

		for (int row = 0; row < b.H; ++row)
		{
			std::memcpy(&atlas[static_cast<size_t>(p.Y + row) * kAtlasWidth + p.X], b.Pixels + static_cast<size_t>(row) * b.W, static_cast<size_t>(b.W));
		}

		Glyph& glyph = m_Glyphs[b.Codepoint];
		glyph.U0 = static_cast<float32>(p.X) / kAtlasWidth;
		glyph.V0 = static_cast<float32>(p.Y) / atlasHeight;
		glyph.U1 = static_cast<float32>(p.X + b.W) / kAtlasWidth;
		glyph.V1 = static_cast<float32>(p.Y + b.H) / atlasHeight;

		stbtt_FreeSDF(b.Pixels, nullptr);
	}

	TextureDesc desc;
	desc.Width = kAtlasWidth;
	desc.Height = static_cast<uint32>(atlasHeight);
	desc.Format = RHIFormat::R8_UNORM;
	desc.Usage = TextureUsage::Sampled;
	desc.InitialData = atlas.data();
	desc.DebugName = "Font SDF " + debugName;
	m_Atlas = device.CreateTexture(desc);

	// Unknown characters render as '?'.
	if (auto it = m_Glyphs.find('?'); it != m_Glyphs.end())
	{
		m_Fallback = it->second;
	}

	CLOG_INFO("[UI] font '{}': {} glyphs, SDF atlas {}x{}", debugName, m_Glyphs.size(), kAtlasWidth, atlasHeight);
	return m_Atlas != nullptr;
}

const Glyph& Font::GetGlyph(uint32 codepoint) const
{
	auto it = m_Glyphs.find(codepoint);
	return it != m_Glyphs.end() ? it->second : m_Fallback;
}

float32 Font::GetKerning(uint32 left, uint32 right) const
{
	if (!m_FontInfo)
	{
		return 0.0f;
	}

	const uint64 key = (static_cast<uint64>(left) << 32) | right;
	if (auto it = m_KerningCache.find(key); it != m_KerningCache.end())
	{
		return it->second;
	}

	const float32 kern = stbtt_GetCodepointKernAdvance(static_cast<stbtt_fontinfo*>(m_FontInfo), static_cast<int>(left), static_cast<int>(right)) * m_Scale;
	m_KerningCache.emplace(key, kern);
	return kern;
}

void Font::BreakLines(std::string_view text, float32 size, float32 wrapWidth, std::vector<TextLine>& lines) const
{
	lines.clear();
	const float32 s = size / kBaseSize;

	TextLine line;
	float32 penX = 0.0f;
	uint32 previous = 0;

	// Last break opportunity on the current line.
	size_t breakAt = std::string::npos;
	float32 widthAtBreak = 0.0f;

	size_t i = 0;
	while (i < text.size())
	{
		const size_t start = i;
		const uint32 cp = DecodeUtf8(text, i);

		if (cp == '\n')
		{
			line.End = start;
			line.Width = penX;
			lines.push_back(line);
			line = { i, i, 0.0f };
			penX = 0.0f;
			previous = 0;
			breakAt = std::string::npos;
			continue;
		}

		const float32 advance = (GetGlyph(cp).Advance + (previous ? GetKerning(previous, cp) : 0.0f)) * s;

		if (cp == ' ')
		{
			breakAt = start;
			widthAtBreak = penX;
		}

		if (wrapWidth > 0.0f && penX + advance > wrapWidth && penX > 0.0f)
		{
			if (breakAt != std::string::npos && breakAt > line.Begin)
			{
				// Wrap at the last space; the space itself is dropped.
				line.End = breakAt;
				line.Width = widthAtBreak;
				lines.push_back(line);
				i = breakAt + 1;
			}
			else
			{
				// A single word longer than the line: hard break before this character.
				line.End = start;
				line.Width = penX;
				lines.push_back(line);
				i = start;
			}

			line = { i, i, 0.0f };
			penX = 0.0f;
			previous = 0;
			breakAt = std::string::npos;
			continue;
		}

		penX += advance;
		previous = cp;
	}

	line.End = text.size();
	line.Width = penX;
	lines.push_back(line);
}

Vec2 Font::MeasureText(std::string_view text, float32 size, float32 wrapWidth) const
{
	std::vector<TextLine> lines;
	BreakLines(text, size, wrapWidth, lines);

	float32 width = 0.0f;
	for (const TextLine& line : lines)
	{
		width = std::max(width, line.Width);
	}

	return { width, GetLineHeight(size) * static_cast<float32>(lines.size()) };
}
