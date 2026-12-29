#include "TilePainter.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include <glm/glm.hpp>

#include <Game/Base/Noise.h>
#include <Game/Blocks/GameBlocks.h>

namespace Strates
{
	namespace
	{
		using glm::vec2, glm::vec3, glm::vec4;

		constexpr vec3 Rgb(int hex) { return vec3(float((hex >> 16) & 255), float((hex >> 8) & 255), float(hex & 255)) / 255.0f; }

		constexpr float kDull = 250.0f / 255.0f;

		// The canvas: repeating noise, soft brush strokes and speckles, all in 0..1 over the tile.
		class Canvas
		{
		public:
			explicit Canvas(std::uint32_t seed) : m_Seed(seed), m_Random(seed) {}

			// Noise that repeats at the tile's edges: `cells` patches across.
			float Clouds(vec2 p, int cellsX, int cellsY, std::uint32_t layer = 0) const
			{
				const vec2 q(p.x * float(cellsX), p.y * float(cellsY));
				const glm::ivec2 i(glm::floor(q));
				vec2 f = q - vec2(i);
				f = f * f * (3.0f - 2.0f * f);
				auto value = [&](int x, int y) { return float(HashCell((x % cellsX + cellsX) % cellsX, (y % cellsY + cellsY) % cellsY, int(layer), m_Seed) & 1023) / 1023.0f; };
				return glm::mix(glm::mix(value(i.x, i.y), value(i.x + 1, i.y), f.x), glm::mix(value(i.x, i.y + 1), value(i.x + 1, i.y + 1), f.x), f.y);
			}
			float Grain(vec2 p, std::uint32_t layer = 9) const { return Clouds(p, kTileSize, kTileSize, layer); }

			void Fill(const std::function<vec4(vec2)>& paint)
			{
				for (int y = 0; y < kTileSize; ++y)
					for (int x = 0; x < kTileSize; ++x)
						m_Colors[y][x] = paint(vec2(float(x) + 0.5f, float(y) + 0.5f) / float(kTileSize));
			}

			// A soft disc, wrapped around the edges.
			void Dab(vec2 center, vec2 radius, vec4 color)
			{
				for (int y = 0; y < kTileSize; ++y)
					for (int x = 0; x < kTileSize; ++x)
					{
						vec2 d = glm::abs(vec2(float(x) + 0.5f, float(y) + 0.5f) / float(kTileSize) - center);
						d = glm::min(d, 1.0f - d) / radius;
						const float cover = glm::clamp((1.0f - glm::dot(d, d)) * 2.5f, 0.0f, 1.0f) * color.a;
						vec4& c = m_Colors[y][x];
						c = vec4(glm::mix(vec3(c), vec3(color), cover), std::max(c.a, cover));
					}
			}

			// What is there does not shine by itself when its block does (voxel_surface.glsl): hardly less than opaque.
			void Dull() { for (auto& row : m_Colors) for (vec4& color : row) color.a = kDull; }

			// One pixel, wrapped around the edges.
			void Dot(int x, int y, vec3 color)
			{
				const auto wrap = [](int at) { return (at % kTileSize + kTileSize) % kTileSize; };
				m_Colors[wrap(y)][wrap(x)] = vec4(color, 1.0f);
			}
			// A pebble: round, lit at its top left, its shadow under it.
			void Stone(vec2 center, vec2 radius, vec3 dark, vec3 light)
			{
				const vec2 at = center * float(kTileSize), size = glm::max(radius * float(kTileSize), vec2(1.1f));
				const auto inside = [&](int x, int y) { const vec2 d = (vec2(float(x), float(y)) + 0.5f - at) / size; return glm::dot(d, d) <= 1.0f; };
				for (int y = int(at.y - size.y) - 1; y <= int(at.y + size.y) + 2; ++y)
					for (int x = int(at.x - size.x) - 1; x <= int(at.x + size.x) + 2; ++x)
					{
						if (inside(x, y)) Dot(x, y, !inside(x - 1, y) || !inside(x, y - 1) ? light * 1.08f : !inside(x + 1, y) || !inside(x, y + 1) ? glm::mix(dark, light, 0.40f) : glm::mix(dark, light, 0.78f));
						else if (inside(x - 1, y - 1) || inside(x, y - 1)) Dot(x, y, dark * 0.72f);
					}
			}
			// A cut stone standing on its point: a lit side, a dark one, a dark line around.
			void Shard(vec2 center, vec2 radius, vec3 light, vec3 color)
			{
				const vec2 at = center * float(kTileSize), size = radius * float(kTileSize);
				const auto far = [&](int x, int y) { const vec2 d = glm::abs(vec2(float(x), float(y)) + 0.5f - at) / size; return std::max(d.x, d.x * 0.55f + d.y * 0.80f); };
				for (int y = int(at.y - size.y) - 2; y <= int(at.y + size.y) + 2; ++y)
					for (int x = int(at.x - size.x) - 2; x <= int(at.x + size.x) + 2; ++x)
					{
						const float d = far(x, y), side = float(x) + 0.5f - at.x, up = at.y - float(y) - 0.5f;
						if (d <= 1.0f) Dot(x, y, up > size.y * 0.45f && side < size.x * 0.4f ? glm::mix(light, vec3(1.0f), 0.35f) : side < -size.x * 0.15f ? light : side < size.x * 0.45f ? color : color * 0.66f);
						else if (std::min({ far(x - 1, y), far(x + 1, y), far(x, y - 1), far(x, y + 1) }) <= 1.0f) Dot(x, y, color * 0.30f);
					}
			}
			// A leaf of six pixels by three, one way or the other.
			void Leaf(vec2 center, bool right, vec3 dark, vec3 middle, vec3 light)
			{
				static const char* const shape[5] = { ".ll...", "lmmml.", "dmmmml", ".dmmmd", "...dd." };
				const int x = int(center.x * float(kTileSize)), y = int(center.y * float(kTileSize));
				for (int row = 0; row < 5; ++row)
					for (int i = 0; i < 6; ++i)
						if (const char c = shape[row][right ? i : 5 - i]; c != '.') Dot(x + i, y + row, c == 'l' ? light : c == 'm' ? middle : dark);
			}

			Random& Dice() { return m_Random; }
			vec2 Anywhere() { return vec2(m_Random.Unit(), m_Random.Unit()); }

			TilePixels Pixels() const
			{
				TilePixels out;
				for (int y = 0; y < kTileSize; ++y)
					for (int x = 0; x < kTileSize; ++x)
					{
						const vec4 c = glm::clamp(m_Colors[y][x], 0.0f, 1.0f) * 255.0f + 0.5f;
						out[std::size_t(y) * kTileSize + x] = { std::uint8_t(c.r), std::uint8_t(c.g), std::uint8_t(c.b), std::uint8_t(c.a) };
					}
				return out;
			}

		private:
			std::uint32_t m_Seed;
			Random m_Random;
			vec4 m_Colors[kTileSize][kTileSize] = {};
		};

		using Painter = std::function<void(Canvas&)>;

		// A few flat colours from dark to light, as a painter mixes them: shadows lean to blue, lights to yellow.
		vec3 Ramp(vec3 dark, vec3 light, float shade, int steps = 5)
		{
			const float at = glm::clamp(std::floor(shade * float(steps)) / float(steps - 1), 0.0f, 1.0f);
			const vec3 lean = glm::mix(vec3(-0.030f, -0.022f, 0.022f), vec3(0.028f, 0.018f, -0.026f), at);
			return glm::mix(dark, light, at) + lean * (light - dark + 0.35f);
		}
		vec4 Paint(vec3 dark, vec3 light, float shade, int steps = 5) { return vec4(Ramp(dark, light, shade, steps), 1.0f); }
		int Pixel32(float at) { return int(std::floor(at * float(kTileSize))); }
		float Chance(int a, int b, int c, int seed) { return float(HashCell(a, b, c, std::uint32_t(seed)) & 1023) / 1023.0f; }

		// Rock laid down in beds of uneven heights, each split here and there: the look the game is named after.
		Painter Beds(vec3 dark, vec3 light, int beds, float wave, float contrast)
		{
			return [=](Canvas& c)
			{
				std::vector<float> tops(1, 0.0f);   // of the beds, from the top of the tile
				for (int i = 0; i < beds; ++i) tops.push_back(tops.back() + 0.65f + 0.7f * Chance(i, beds, 1, 77));
				for (float& top : tops) top /= tops.back();
				c.Fill([&](vec2 p)
				{
					const float y = glm::fract(p.y + (c.Clouds(p, 3, 2) - 0.5f) * wave + 1.0f);
					int bed = 0;
					while (bed + 1 < beds && y >= tops[std::size_t(bed) + 1]) ++bed;
					const float from = (y - tops[std::size_t(bed)]) * float(kTileSize), left = (tops[std::size_t(bed) + 1] - y) * float(kTileSize);   // pixels
					float shade = 0.48f + (Chance(bed, 5, 1, 77) - 0.5f) * contrast * 0.8f + (c.Clouds(p, 5, 9, 2) - 0.5f) * 0.45f + (c.Grain(p) - 0.5f) * 0.12f;
					if (from < 1.0f) shade += 0.24f;                    // lit from above
					if (left <= 1.0f) shade -= 0.42f;                   // the joint
					else
					{
						const float split = glm::fract(Chance(bed, 9, 2, 31) + 0.04f * std::floor(from * 0.5f));   // a crack that goes down in steps
						const float away = glm::fract(p.x - split + 1.0f) * float(kTileSize);
						if (Chance(bed, 4, 3, 13) < 0.75f) { if (away < 1.0f) shade -= 0.34f; else if (away < 2.0f) shade += 0.12f; }
					}
					return Paint(dark, light, shade);
				});
			};
		}

		// A moving belt: chevrons that point to +X, -X, +Z or -Z.
		Painter Belt(int way, vec3 dark, vec3 bright)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const float along = way == 0 ? p.x : way == 1 ? 1.0f - p.x : way == 2 ? p.y : 1.0f - p.y, across = std::abs((way < 2 ? p.y : p.x) - 0.5f);
					const float band = (along + across) * 2.0f, chevron = band - std::floor(band);
					vec3 color = dark * (0.85f + 0.3f * c.Clouds(p, 6, 6));
					if (across < 0.34f && chevron < 0.34f) color = bright * (0.9f + 0.2f * c.Grain(p));
					if (across > 0.42f) color = vec3(0.45f, 0.38f, 0.48f);   // the rails
					return vec4(color, 1.0f);
				});
			};
		}

		// Loose ground: crumbs of three sizes, and a few pebbles with their light and their shadow.
		Painter Loose(vec3 dark, vec3 light, vec3 pebble, int pebbles)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const float here = c.Clouds(p, 11, 11, 1), above = c.Clouds(p - vec2(1.0f, 1.0f) / float(kTileSize) + 1.0f, 11, 11, 1);
					return Paint(dark, light, 0.12f + c.Clouds(p, 4, 4) * 0.34f + here * 0.34f + (here - above) * 0.9f + c.Grain(p) * 0.14f);
				});
				for (int i = 0; i < pebbles; ++i)
				{
					const vec2 at = glm::floor(c.Anywhere() * float(kTileSize)) / float(kTileSize);
					const float size = 0.040f + c.Dice().Unit() * 0.045f;
					c.Stone(at, vec2(size * 1.35f, size), dark, pebble);
				}
			};
		}

		// A mineral grown in rock: angular shards in bunches, one side in the light, set in a dark bed.
		Painter Vein(Painter rock, vec3 core, vec3 edge, int bunches, int turn = 0)
		{
			return [=](Canvas& c)
			{
				rock(c);
				for (int i = 0; i < turn; ++i) c.Dice().Next();   // two minerals of one rock are not laid out alike
				const int across = bunches > 4 ? 3 : 2;   // spread over the tile, never in one heap
				for (int i = 0; i < std::min(bunches, across * across); ++i)
				{
					const vec2 at = (vec2(float(i * (across == 3 ? 2 : 3) % (across * across) % across), float(i * (across == 3 ? 2 : 3) % (across * across) / across)) + 0.32f + 0.36f * c.Anywhere()) / float(across);
					const float size = across == 3 ? 0.80f : 1.0f, side = c.Dice().Chance(0.5f) ? 1.0f : -1.0f;
					c.Shard(at + vec2(-0.105f * side, 0.055f) * size, vec2(0.062f, 0.080f) * size, core, edge);
					c.Shard(at + vec2(0.100f * side, 0.075f) * size, vec2(0.055f, 0.065f) * size, core, edge);
					c.Shard(at, vec2(0.092f, 0.140f) * size, core, edge);
				}
			};
		}

		// ---- Grounds without a direction ----
		// The mesher turns these tiles at random from one block to the next (BlockTraits::Turned), so that no grid shows:
		// nothing in them may say where the light comes from, nor be larger than a few pixels, nor be cut at the edge.

		// A lawn from above: short blades that lie every way.
		Painter Turf(vec3 dark, vec3 light, int blades)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p) { return Paint(dark, light, 0.16f + 0.26f * c.Clouds(p, 16, 16) + 0.22f * c.Grain(p)); });
				static const glm::ivec2 ways[] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
				for (int i = 0; i < blades; ++i)
				{
					const glm::ivec2 foot(c.Dice().Range(0, kTileSize - 1), c.Dice().Range(0, kTileSize - 1)), way = ways[c.Dice().Range(0, 7)];
					const float tone = 0.40f + 0.38f * c.Dice().Unit();
					const int tall = c.Dice().Range(2, 3);
					for (int k = 0; k < tall; ++k) c.Dot(foot.x + way.x * k, foot.y + way.y * k, Ramp(dark, light, tone + (k + 1 == tall ? 0.22f : 0.0f)));
				}
			};
		}

		// Crumbs of every size, one over the other, and a few pebbles lying any way, light in their middle.
		Painter Scattered(vec3 dark, vec3 light, vec3 pebble, int pebbles)
		{
			return [=](Canvas& c)
			{
				const auto lump = [&](vec2 at, vec2 size, float turn, const auto& color)   // pixels
				{
					const float x = std::cos(turn), y = std::sin(turn);
					const int reach = int(std::max(size.x, size.y)) + 2;
					for (int py = int(at.y) - reach; py <= int(at.y) + reach; ++py)
						for (int px = int(at.x) - reach; px <= int(at.x) + reach; ++px)
						{
							const vec2 d = vec2(float(px), float(py)) + 0.5f - at, along = vec2(d.x * x + d.y * y, d.y * x - d.x * y);
							if (const float far = glm::length(along / size); far <= 1.0f + 1.0f / size.x) color(px, py, far);
						}
				};
				c.Fill([&](vec2 p) { return Paint(dark, light, 0.42f + 0.24f * (c.Grain(p) - 0.5f)); });
				for (int i = 0; i < 260; ++i)
				{
					const float tone = 0.12f + 0.66f * c.Dice().Unit();
					lump(c.Anywhere() * float(kTileSize), vec2(0.8f + 1.5f * c.Dice().Unit(), 0.7f + 1.0f * c.Dice().Unit()), 6.28f * c.Dice().Unit(), [&](int x, int y, float far) { if (far <= 1.0f) c.Dot(x, y, Ramp(dark, light, tone)); });
				}
				for (int i = 0; i < pebbles; ++i)
				{
					// Apart from each other, else the tile shows as a flower that comes back.
					const vec2 at = 3.5f + (vec2(float(i * 2 % 3), float((i + i / 3) % 3)) + 0.1f + 0.8f * c.Anywhere()) * float(kTileSize - 7) / 3.0f, size(1.5f + 1.3f * c.Dice().Unit(), 1.1f + 0.7f * c.Dice().Unit());
					lump(at, size, 6.28f * c.Dice().Unit(), [&](int x, int y, float far) { c.Dot(x, y, far < 0.55f ? glm::mix(light, pebble, 0.65f) : far <= 1.0f ? glm::mix(light, pebble, 0.25f) : Ramp(dark, light, 0.12f)); });
				}
			};
		}

		// The side of a covered block: the cover hangs over the ground in uneven fringes. Only the cover takes
		// the colour of the plants, as on top.
		Painter Hanging(vec3 coverDark, vec3 coverLight, Painter under)
		{
			return [=](Canvas& c)
			{
				under(c);
				const TilePixels ground = c.Pixels();
				c.Fill([&](vec2 p)
				{
					const int x = Pixel32(p.x), y = Pixel32(p.y);
					const Pixel& g = ground[std::size_t(y) * kTileSize + std::size_t(x)];
					const vec3 soil = vec3(g.R, g.G, g.B) / 255.0f;
					const auto reach = [&](int at) { at = (at + kTileSize) % kTileSize; return 5 + int(4.0f * c.Clouds(vec2((float(at) + 0.5f) / float(kTileSize), 0.0f), 6, 1, 4)) + (Chance(at / 2, 3, 4, 5) < 0.45f ? 2 : 0) + (Chance(at, 7, 4, 5) < 0.30f ? 1 : 0); };
					const int end = reach(x);
					if (y > end + 2) return vec4(soil, kDull);
					if (y > end) return vec4(soil * (y == end + 1 ? 0.52f : 0.76f), kDull);   // its shadow
					float shade = 0.34f + 0.40f * Chance(x, y / 4, 5, 9) + 0.18f * c.Clouds(p, 5, 5, 3);
					if (y == 0) shade += 0.25f;
					if (y == end) shade -= 0.30f;
					return vec4(Ramp(coverDark, coverLight, shade), 1.0f);
				});
			};
		}

		// A cut trunk: rings a little off centre, a split, the bark around.
		Painter Rings(vec3 dark, vec3 light)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const vec2 q = p - vec2(0.48f, 0.52f);
					const float r = glm::length(q) * 2.0f + (c.Clouds(p, 4, 4) - 0.5f) * 0.20f, square = std::max(std::abs(p.x - 0.5f), std::abs(p.y - 0.5f)) * float(kTileSize);
					if (square > 14.0f) return Paint(dark * 0.62f, dark, 0.25f + 0.6f * c.Clouds(p, 9, 9, 1) + (p.y < 0.05f ? 0.2f : 0.0f), 4);
					const float ring = r * 5.0f, in = glm::fract(ring);
					float shade = 0.62f + (Chance(int(ring), 2, 6, 7) - 0.5f) * 0.36f + (in < 0.28f ? -0.30f : 0.0f) + (c.Grain(p) - 0.5f) * 0.10f;
					const float turn = std::atan2(q.y, q.x);
					if (std::abs(turn - 0.7f) < 0.05f / (0.2f + r) && r > 0.15f && r < 0.8f) shade -= 0.45f;   // a split
					if (square > 13.0f) shade -= 0.35f;
					return Paint(dark, light, shade);
				});
			};
		}

		// Long plates of bark, ridged, with a gap between two of them; `across`: rings around the trunk.
		Painter Bark(vec3 dark, vec3 light, int bands, bool across)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const vec2 q = across ? vec2(p.y, p.x) : p;
					const float bend = (c.Clouds(q, 2, 4) - 0.5f) * 0.10f;
					const float at = glm::fract(q.x + bend + 1.0f) * float(bands);
					const int plate = int(at);
					const float in = glm::fract(at) * float(kTileSize) / float(bands);   // pixels from its lit side
					const float wide = float(kTileSize) / float(bands), along = glm::fract(q.y + Chance(plate, 1, 8, 5)) * 2.0f;
					float shade = 0.52f + (Chance(plate, int(along), 8, 5) - 0.5f) * 0.34f + (c.Clouds(vec2(q.x, q.y), 16, 5, 1) - 0.5f) * 0.42f;
					if (in < 1.0f) shade += 0.22f;
					if (in > wide - 1.4f) shade -= 0.50f;
					if (glm::fract(along) * 0.5f * float(kTileSize) < 1.0f) shade -= 0.34f;   // where a plate ends
					return Paint(dark, light, shade);
				});
			};
		}

		// Four boards, each its own wood: grain that runs along, a knot, pegs, a dark line between two.
		Painter Planks()
		{
			return [](Canvas& c)
			{
				const vec3 dark = Rgb(0x9A654F), light = Rgb(0xEBC097);
				c.Fill([&](vec2 p)
				{
					const int x = Pixel32(p.x), y = Pixel32(p.y), board = y / 8, in = y % 8;
					const int joint = int(Chance(board, 3, 1, 21) * 30.0f), from = (x - joint + kTileSize) % kTileSize;
					const vec2 knot(glm::fract(p.x - Chance(board, 5, 1, 21) + 0.5f) - 0.5f, (float(in) - 3.5f) / 32.0f);
					const float ring = glm::length(knot * vec2(0.55f, 1.0f)) * 32.0f;
					const bool knotted = Chance(board, 6, 1, 21) < 0.6f;
					float shade = 0.60f + (Chance(board, 1, 1, 21) - 0.5f) * 0.30f + (c.Clouds(p + vec2(0.0f, knotted ? 0.09f * std::exp(-ring * 0.45f) : 0.0f), 3, 20, std::uint32_t(board)) - 0.5f) * 0.55f;
					if (knotted && ring < 1.3f) shade = 0.12f;
					if (in == 0) shade += 0.20f;
					if (in == 7) shade = -0.1f;
					else if (from == 0) shade = 0.05f;
					else if ((from == 2 || from == kTileSize - 2) && (in == 2 || in == 5)) shade = 0.10f;   // pegs
					return Paint(dark, light, shade, 6);
				});
			};
		}

		// Planks held by two hoops of iron.
		void Staves(Canvas& c)
		{
			Planks()(c);
			for (const float y : { 0.10f, 0.90f })
				for (float x = 0.02f; x < 1.0f; x += 0.04f) { c.Dab(vec2(x, y), vec2(0.04f, 0.055f), vec4(Rgb(0x5A5168), 1.0f)); c.Dab(vec2(x, y - 0.03f), vec2(0.04f, 0.014f), vec4(Rgb(0x8E86A0), 1.0f)); }
		}

		// Cut stones of uneven widths, bedded like the rock they come from: each lit above, in shadow below.
		Painter Masonry(vec3 dark, vec3 light)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const int x = Pixel32(p.x), y = Pixel32(p.y), course = y / 8, in = y % 8;
					const int shift = int(Chance(course, 1, 0, 3) * 31.0f), cut = 12 + int(Chance(course, 2, 0, 3) * 8.0f);
					const int along = (x + shift) % kTileSize, stone = along < cut ? 0 : 1, wide = stone ? kTileSize - cut : cut, at = stone ? along - cut : along;
					if (in == 7 || at == wide - 1) return vec4(Ramp(dark, light, 0.0f) * 0.62f, 1.0f);
					float shade = 0.34f + Chance(course, stone, 4, 3) * 0.32f + (c.Clouds(p, 9, 9) - 0.5f) * 0.42f;
					if (in == 0 || at == 0) shade += 0.22f;
					if (in == 6 || at == wide - 2) shade -= 0.20f;
					if ((in == 0 || in == 6) && (at == 0 || at == wide - 2)) return vec4(Ramp(dark, light, 0.0f) * 0.75f, 1.0f);   // worn corners
					return Paint(dark, light, shade);
				});
			};
		}

		// Tall blades from the bottom of the tile (not over its edge: dabs wrap around), see-through elsewhere.
		Painter Blades(vec3 dark, vec3 light, int count, float tallest)
		{
			return [=](Canvas& c)
			{
				c.Fill([](vec2) { return vec4(0.0f); });
				for (int i = 0; i < count; ++i)
				{
					const float foot = 0.12f + 0.76f * (float(i) + 0.5f) / float(count), lean = (c.Dice().Unit() - 0.5f) * 0.35f;
					const float tall = tallest * (0.55f + c.Dice().Unit() * 0.45f);
					for (float t = 0.0f; t < 1.0f; t += 0.02f)
						c.Dab(vec2(foot + lean * t * t, 0.965f - tall * t), vec2(0.036f * (1.15f - t), 0.03f), vec4(glm::mix(dark, light, t), 1.0f));
				}
			};
		}

		Painter Leaves()
		{
			return [](Canvas& c)
			{
				// Overlapping leaves, each with its lit edge and its shadow; gaps let the light through.
				c.Fill([](vec2) { return vec4(0.30f, 0.30f, 0.30f, 0.0f); });
				for (int i = 0; i < 58; ++i)
				{
					const vec2 at = glm::floor(c.Anywhere() * float(kTileSize)) / float(kTileSize);
					const float tone = 0.48f + 0.36f * float(i) / 58.0f + 0.12f * c.Dice().Unit();   // the last ones are on top, in the light
					c.Leaf(at, (c.Dice().Next() & 1) != 0, vec3(tone * 0.62f), vec3(tone), vec3(std::min(tone * 1.22f, 1.0f)));
				}
			};
		}

		// A young tree on its thin stem. `look`: flat layers of leaves, a bulb, or a cap.
		Painter Sapling(vec3 dark, vec3 light, vec3 leafDark, vec3 leafLight, int look)
		{
			return [=](Canvas& c)
			{
				c.Fill([](vec2) { return vec4(0.0f); });
				const float top = look == 1 ? 0.26f : 0.22f;
				for (float y = top; y < 1.0f; y += 0.03f) { c.Dab(vec2(0.5f, y), vec2(0.055f, 0.035f), vec4(dark, 1.0f)); c.Dab(vec2(0.48f, y), vec2(0.028f, 0.03f), vec4(light, 1.0f)); }
				const auto puff = [&](float x, float y, float wide, float high)
				{
					c.Dab(vec2(x, y), vec2(wide, high), vec4(leafDark, 1.0f));
					c.Dab(vec2(x - 0.02f, y - high * 0.30f), vec2(wide * 0.84f, high * 0.62f), vec4(glm::mix(leafDark, leafLight, 0.55f), 1.0f));
					c.Dab(vec2(x - wide * 0.25f, y - high * 0.45f), vec2(wide * 0.42f, high * 0.30f), vec4(leafLight, 1.0f));
				};
				if (look == 0) { puff(0.5f, 0.62f, 0.36f, 0.10f); puff(0.5f, 0.38f, 0.27f, 0.10f); puff(0.5f, 0.17f, 0.17f, 0.09f); }
				else if (look == 1) { puff(0.5f, 0.20f, 0.16f, 0.15f); puff(0.33f, 0.66f, 0.13f, 0.05f); puff(0.67f, 0.54f, 0.13f, 0.05f); }
				else { puff(0.5f, 0.26f, 0.38f, 0.16f); for (const float x : { 0.20f, 0.80f }) c.Dab(vec2(x, 0.42f), vec2(0.045f, 0.06f), vec4(1.0f, 0.90f, 0.55f, 1.0f)); }
			};
		}

		// A crop: blades, and its fruits when there are some.
		Painter Crop(vec3 dark, vec3 light, int blades, float tall, vec3 fruit, int fruits, vec2 size)
		{
			return [=](Canvas& c)
			{
				Blades(dark, light, blades, tall)(c);
				for (int i = 0; i < fruits; ++i)
				{
					const vec2 at(0.16f + 0.68f * (float(i) + 0.5f) / float(fruits), 0.20f + 0.16f * float((i * 2) % 3));
					c.Dab(at, size, vec4(fruit * 0.75f, 1.0f));
					c.Dab(at - size * 0.15f, size * 0.68f, vec4(fruit, 1.0f));
					c.Dab(at - size * 0.3f, size * 0.25f, vec4(glm::min(fruit * 1.35f, vec3(1.0f)), 1.0f));
				}
			};
		}
		// A winding stem and its long leaves. It meets itself from tile to tile; `tip`: it ends there.
		Painter Kelp(bool tip)
		{
			return [=](Canvas& c)
			{
				const vec3 dark = Rgb(0x2C6B52), light = Rgb(0x8FCB74);
				c.Fill([](vec2) { return vec4(0.0f); });
				const auto stem = [](float y) { return 0.5f + 0.07f * std::sin(y * 6.2831853f); };
				for (int leaf = 0; leaf < 4; ++leaf)
				{
					const float from = 0.98f - 0.25f * float(leaf), side = leaf % 2 ? 1.0f : -1.0f, size = tip ? 1.0f - 0.2f * float(leaf) : 1.0f;
					for (float t = 0.0f; t < 1.0f; t += 0.03f)
					{
						const float y = from - 0.30f * t * size;
						if (tip && y < 0.04f) break;   // nothing comes back at the other edge
						c.Dab(vec2(stem(from) + side * 0.36f * size * std::sin(t * 1.7f), y), vec2(0.052f * (1.2f - t), 0.040f), vec4(glm::mix(dark, light, 0.25f + 0.75f * t), 1.0f));
					}
				}
				for (float y = tip ? 0.10f : 0.0f; y < (tip ? 0.965f : 1.0f); y += 0.02f) c.Dab(vec2(stem(y), y), vec2(tip ? 0.020f + 0.026f * y : 0.046f, 0.03f), vec4(glm::mix(dark, light, 0.30f), 1.0f));
			};
		}

		void Bell(Canvas& c)
		{
			Blades(Rgb(0x2F6F6B), Rgb(0x57A892), 3, 0.62f)(c);
			for (int i = 0; i < 3; ++i)
			{
				const vec2 at(0.24f + 0.26f * float(i), 0.34f + 0.12f * float((i * 2) % 3));
				c.Dab(at, vec2(0.12f, 0.10f), vec4(Rgb(0xF2A65E), 1.0f));
				c.Dab(at - vec2(0.0f, 0.02f), vec2(0.07f, 0.06f), vec4(Rgb(0xFFE3A6), 1.0f));
			}
		}

		void Glass(Canvas& c)
		{
			c.Fill([&](vec2 p)
			{
				// Lead lines around four panes, of which only corners are coloured.
				const vec2 q = glm::abs(p - 0.5f);
				if (std::max(q.x, q.y) > 0.455f) return vec4(Rgb(0x5B5470), 1.0f);
				if (std::abs(q.x + q.y - 0.5f) < 0.035f) return vec4(Rgb(0x7A7192), 1.0f);
				if (q.x + q.y > 0.5f) return vec4(((p.x < 0.5f) == (p.y < 0.5f)) ? Rgb(0x8FD8CC) : Rgb(0xF3B79B), 1.0f);
				return vec4(0.8f, 0.9f, 0.95f, 0.0f);
			});
		}

		void Lantern(Canvas& c)
		{
			c.Fill([&](vec2 p)
			{
				const float rib = std::abs(std::fmod(p.x * 4.0f, 1.0f) - 0.5f);
				const float glow = 1.0f - glm::length(p - vec2(0.5f, 0.6f)) * 0.7f;
				if (p.y < 0.50f || p.y > 0.94f) return vec4(Rgb(0x6B4A5C), 1.0f);
				return vec4(glm::mix(Rgb(0xE9873F), Rgb(0xFFF0B8), glm::clamp(glow, 0.0f, 1.0f)) * (rib > 0.42f ? 0.75f : 1.0f), 1.0f);
			});
		}

		// The press: a plate sliding between two wooden posts, over the pile.
		void PressSide(Canvas& c)
		{
			Planks()(c);
			const TilePixels wood = c.Pixels();
			c.Fill([&](vec2 p)
			{
				const Pixel& w = wood[std::size_t(p.y * kTileSize) * kTileSize + std::size_t(p.x * kTileSize)];
				const vec3 plank = vec3(w.R, w.G, w.B) / 255.0f;
				if (p.x < 0.16f || p.x > 0.84f || p.y > 0.86f) return vec4(plank * 0.8f, 1.0f);
				if (p.y < 0.30f) return vec4(glm::mix(Rgb(0x57506F), Rgb(0x9D95B6), c.Clouds(p, 9, 5) * 0.8f) * (p.y > 0.25f ? 0.6f : 1.0f), 1.0f);
				if (p.y < 0.50f) return vec4(std::abs(p.x - 0.5f) < 0.07f ? Rgb(0xC9B6C4) : Rgb(0x2B2036), 1.0f);
				const int bed = int((p.y - 0.50f) / 0.12f);
				const vec3 beds[3] = { Rgb(0xEBBE78), Rgb(0xF0B9AE), Rgb(0x9CC4D3) };
				return vec4(beds[std::min(bed, 2)] * (0.8f + 0.2f * c.Grain(p)), 1.0f);
			});
		}

		// The hearth: a round mouth full of embers in the masonry.
		void HearthSide(Canvas& c)
		{
			Masonry(Rgb(0x57506F), Rgb(0x9D95B6))(c);
			c.Dab(vec2(0.5f, 0.56f), vec2(0.40f, 0.36f), vec4(Rgb(0xC98A5A), 1.0f));
			c.Dab(vec2(0.5f, 0.56f), vec2(0.32f, 0.28f), vec4(Rgb(0x2A1420), 1.0f));
			for (int i = 0; i < 9; ++i) c.Dab(vec2(0.28f + 0.055f * float(i), 0.68f - 0.03f * float(i % 3)), vec2(0.05f, 0.05f), vec4(i % 2 ? Rgb(0xFFD27A) : Rgb(0xE9562F), 1.0f));
		}

		void Bulb(Canvas& c)
		{
			c.Fill([&](vec2 p)
			{
				const float cell = c.Clouds(p, 5, 5) * 0.6f + c.Clouds(p, 10, 10, 1) * 0.4f;
				return vec4(glm::mix(Rgb(0x3FA6A0), Rgb(0xD9FFE4), glm::smoothstep(0.25f, 0.75f, cell)), 1.0f);
			});
		}

		// Shale with a thread of light winding between its beds.
		Painter Seams(vec3 light)
		{
			return [=](Canvas& c)
			{
				Beds(Rgb(0x57506F), Rgb(0x8E86A8), 6, 0.10f, 0.5f)(c);
				for (int row = 0; row < 2; ++row)
					for (int i = 0; i < 24; ++i)
					{
						const float t = (float(i) + 0.5f) / 24.0f;
						c.Dab(vec2(t, 0.28f + 0.44f * float(row) + 0.09f * std::sin(t * 6.2832f * float(row + 1))), vec2(0.045f), vec4(light, 1.0f));
					}
			};
		}

		// Four panes in a frame of slate.
		Painter Panes(vec3 low, vec3 high)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const vec2 q = glm::abs(glm::fract(p * 2.0f) - 0.5f) * 2.0f;
					if (std::max(q.x, q.y) > 0.80f) return vec4(Rgb(0x3A3350), 1.0f);
					return vec4(glm::mix(high, low, glm::length(q) * 0.7f + 0.2f * c.Clouds(p, 6, 6)), 1.0f);
				});
			};
		}

		// One colour laid with a wide brush.
		Painter Plaster(vec3 color)
		{
			return [=](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::min(color * (0.90f + 0.14f * c.Clouds(p, 3, 7) + 0.05f * c.Grain(p)), vec3(1.0f)), 1.0f); }); };
		}

		// Threads one over the other, with a hem.
		Painter Woven(vec3 color)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const bool over = (int(p.x * 16.0f) + int(p.y * 16.0f)) % 2 == 0;
					const float edge = std::min(std::min(p.x, 1.0f - p.x), std::min(p.y, 1.0f - p.y));
					const vec3 thread = color * (over ? 1.02f : 0.88f) * (0.94f + 0.08f * c.Clouds(p, 4, 9));
					return vec4(glm::min(edge > 0.0625f && edge < 0.125f ? glm::mix(thread, vec3(1.0f, 0.95f, 0.85f), 0.45f) : thread, vec3(1.0f)), 1.0f);
				});
			};
		}

		// Seen through, held in a thin frame.
		Painter Stained(vec3 color)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const vec2 q = glm::abs(p - 0.5f);
					const bool frame = std::max(q.x, q.y) > 0.46f;
					return vec4(color * (frame ? 0.6f : 0.95f + 0.1f * c.Clouds(p, 4, 4)), frame ? 0.95f : 0.50f);
				});
			};
		}

		Painter DoorHalf(bool upper)
		{
			return [=](Canvas& c)
			{
				Planks()(c);
				for (int i = 0; i < 24; ++i)   // a brace across, from one half to the other
				{
					const float t = float(i) / 23.0f;
					c.Dab(vec2(0.14f + 0.72f * t, upper ? 0.93f : 0.10f), vec2(0.05f), vec4(Rgb(0x57384A), 1.0f));
				}
				if (upper) { c.Dab(vec2(0.5f, 0.42f), vec2(0.30f), vec4(Rgb(0x57384A), 1.0f)); c.Dab(vec2(0.5f, 0.42f), vec2(0.23f), vec4(Rgb(0xFFDFA0), 1.0f)); }
				else c.Dab(vec2(0.82f, 0.12f), vec2(0.07f), vec4(Rgb(0xE0A53A), 1.0f));
			};
		}

		void Ladder(Canvas& c)
		{
			c.Fill([&](vec2 p)
			{
				const bool pole = std::abs(std::abs(p.x - 0.5f) - 0.34f) < 0.07f, rung = glm::fract(p.y * 4.0f) < 0.36f && std::abs(p.x - 0.5f) < 0.40f;
				return pole || rung ? vec4(glm::mix(Rgb(0x8A5A4A), Rgb(0xD9A77C), c.Clouds(p, 9, 5)) * (rung && !pole ? 0.9f : 1.0f), 1.0f) : vec4(0.0f);
			});
		}

		// Laths over and under each other, with holes between.
		void Wicker(Canvas& c)
		{
			c.Fill([&](vec2 p)
			{
				const vec2 cell = p * 4.0f, in = glm::fract(cell);
				const bool lath = std::abs(in.y - 0.5f) < 0.26f, post = std::abs(in.x - 0.5f) < 0.20f, over = (int(cell.x) + int(cell.y)) % 2 == 0;
				if (!lath && !post) return vec4(0.0f);
				const float shade = post && (!lath || over) ? 0.80f : 1.0f - 0.22f * std::abs(in.x - 0.5f);
				return vec4(glm::mix(Rgb(0x9A6A3C), Rgb(0xE2B878), c.Clouds(p, 9, 5)) * shade, 1.0f);
			});
		}

		void Books(Canvas& c)
		{
			Planks()(c);
			static const vec3 covers[] = { Rgb(0xC8434A), Rgb(0x3F78BE), Rgb(0xF2CB55), Rgb(0x55A66B), Rgb(0x8A5BC0), Rgb(0xF0DCCB) };
			for (int shelf = 0; shelf < 2; ++shelf)
			{
				const float low = 0.08f + 0.48f * float(shelf);
				for (int i = 0; i < 7; ++i)
				{
					const float x = 0.14f + 0.12f * float(i), tall = 0.13f + 0.05f * c.Dice().Unit();
					c.Dab(vec2(x, low + 0.20f), vec2(0.075f, 0.20f), vec4(Rgb(0x2A2036), 1.0f));
					c.Dab(vec2(x, low + 0.37f - tall), vec2(0.055f, tall), vec4(covers[c.Dice().Range(0, 5)], 1.0f));
				}
			}
		}

		// The minerals, painted in any rock: "ferrane@ocrelle" is iron in yellow stone.
		struct Mineral { const char* Key; std::uint32_t Core, Edge; int Bunches; };
		constexpr Mineral kMinerals[] = {
			{ "braisite", 0xFFD27A, 0xD9492F, 3 }, { "verdine", 0xC9FFD9, 0x2FA27A, 3 }, { "ferrane", 0xF4E7DA, 0xA3887C, 4 },
			{ "luminelle", 0xFFFFFF, 0x7FD6FF, 6 }, { "cobalt", 0xCFE4FF, 0x2F5CE8, 5 }, { "aurine", 0xFFF2B0, 0xE0A53A, 4 },
		};

		const std::unordered_map<std::string, Painter>& Painters()
		{
			static const Painter soil = Scattered(Rgb(0x4A3144), Rgb(0x6E4A5E), Rgb(0x9A7886), 5);
			static const Painter schist = Beds(Rgb(0x57506F), Rgb(0x8E86A8), 6, 0.20f, 0.55f);
			static const std::unordered_map<std::string, Painter> painters = {
				{ "fondement", Beds(Rgb(0x15131F), Rgb(0x3A3350), 3, 0.5f, 1.0f) },
				{ "nuitee", Beds(Rgb(0x262A44), Rgb(0x4B5478), 5, 0.24f, 0.6f) },
				{ "schiste", schist },
				{ "ocrelle", Beds(Rgb(0xB8783F), Rgb(0xEBBE78), 8, 0.12f, 0.7f) },
				{ "rosepierre", Beds(Rgb(0xB86F74), Rgb(0xF0B9AE), 5, 0.16f, 0.6f) },
				{ "bleuargile", Beds(Rgb(0x5B86A3), Rgb(0x9CC4D3), 4, 0.10f, 0.4f) },
				{ "terreau", Scattered(Rgb(0x4A3144), Rgb(0x6E4A5E), Rgb(0x9A7886), 3) },
				{ "tapis_dessus", Turf(vec3(0.60f), vec3(0.92f), 150) },
				{ "tapis_cote", Hanging(vec3(0.62f), vec3(0.94f), soil) },
				{ "poudrelle", Scattered(Rgb(0xF0B595), Rgb(0xFBD6B8), Rgb(0xFCE4CC), 0) },
				{ "givrine", Scattered(Rgb(0xD6DEF4), Rgb(0xF9FBFF), Rgb(0xFFFFFF), 0) },
				{ "givrine_cote", Hanging(Rgb(0xC3CCEA), Rgb(0xF6F8FF), soil) },
				{ "lamellier_ecorce", Bark(Rgb(0xA98C86), Rgb(0xF0DCCB), 4, true) },
				{ "lamellier_coupe", Rings(Rgb(0xC08C70), Rgb(0xF1CCA4)) },
				{ "lamelles", Leaves() },
				{ "flutier_ecorce", Bark(Rgb(0x2C5A60), Rgb(0x5E9C94), 5, false) },
				{ "flutier_coupe", Rings(Rgb(0x2C5A60), Rgb(0x9FD0BE)) },
				{ "bulbe", Bulb },
				{ "frisette", Blades(vec3(0.55f), vec3(1.0f), 8, 0.92f) },
				{ "clochelume", Bell },
				{ "pousse", Sapling(Rgb(0x8A5F49), Rgb(0xD9A987), Rgb(0x2C7A66), Rgb(0x7FD9B0), 0) },
				{ "pousse_flute", Sapling(Rgb(0x56508C), Rgb(0xA9A2E0), Rgb(0xE0A048), Rgb(0xFFF0B4), 1) },
				{ "pousse_ombelle", Sapling(Rgb(0x8F86A8), Rgb(0xEDE6F6), Rgb(0x3C6FA0), Rgb(0x9FD4F0), 2) },
				{ "algue", Kelp(false) },
				{ "algue_pointe", Kelp(true) },
				{ "herbe_mer", Blades(Rgb(0x2F7F78), Rgb(0x8FE0C0), 9, 0.95f) },
				{ "algue_lueur", Crop(Rgb(0x2F5F78), Rgb(0x7FC8D8), 4, 0.80f, Rgb(0xD8FFE8), 4, vec2(0.07f, 0.09f)) },
				{ "coquille", Beds(Rgb(0x9A7F9C), Rgb(0xF2DCE4), 6, 0.10f, 0.6f) },
				{ "perle", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0xD8CFEA), Rgb(0xFFFFFF), c.Clouds(p, 4, 4)), 1.0f); }); } },
				{ "corail_rose", Loose(Rgb(0xC24F72), Rgb(0xF79AA8), Rgb(0xFFD3CF), 16) },
				{ "corail_or", Loose(Rgb(0xC9803A), Rgb(0xF6C46A), Rgb(0xFFF0B8), 16) },
				{ "corail_bleu", Loose(Rgb(0x3A62B0), Rgb(0x74B4EE), Rgb(0xD0F4FF), 16) },
				{ "terre_cuite", Beds(Rgb(0x9A4E3A), Rgb(0xE0976A), 4, 0.10f, 0.5f) },
				{ "suie", Beds(Rgb(0x2C2029), Rgb(0x5A4350), 5, 0.26f, 0.6f) },
				{ "email", [](Canvas& c) { c.Fill([&](vec2 p) { const float crack = std::abs(c.Clouds(p, 5, 5, 3) - 0.5f); const vec3 blue = glm::mix(Rgb(0x2A4FB8), Rgb(0x6FB6F2), c.Clouds(p, 3, 3) * 0.6f + c.Clouds(p, 9, 9, 1) * 0.4f); return vec4(crack < 0.025f ? blue * 0.86f : blue, 1.0f); }); } },
				{ "email_cote", [](Canvas& c) { Beds(Rgb(0x9A4E3A), Rgb(0xE0976A), 4, 0.10f, 0.5f)(c); for (int i = 0; i < 8; ++i) { const float x = (float(i) + 0.5f) / 8.0f, tall = 0.12f + 0.20f * c.Dice().Unit(); for (int k = 0; k < 6; ++k) c.Dab(vec2(x, tall * float(k) / 5.0f), vec2(0.085f, 0.07f), vec4(glm::mix(Rgb(0x6FB6F2), Rgb(0x2A4FB8), float(k) / 5.0f), 1.0f)); } } },
				{ "cheminee", Bark(Rgb(0x7E3F34), Rgb(0xD0825C), 3, true) },
				{ "cheminee_coupe", Rings(Rgb(0x5C2F30), Rgb(0xD0825C)) },
				{ "verre_souffle", Loose(Rgb(0xE8743A), Rgb(0xFFC27A), Rgb(0xFFF3CE), 14) },
				{ "verre_fondu", [](Canvas& c) { c.Fill([&](vec2 p) { const float flow = c.Clouds(p, 3, 5) * 0.65f + c.Clouds(p, 7, 11, 1) * 0.35f; vec3 color = glm::mix(Rgb(0xF07A2C), Rgb(0xFFB044), glm::smoothstep(0.25f, 0.75f, flow)); if (std::abs(flow - 0.5f) < 0.03f) color = Rgb(0xFFCB74); return vec4(color, 1.0f); }); } },
				{ "fleur_verre", Crop(Rgb(0x3A4A9A), Rgb(0x8FB8F8), 5, 0.80f, Rgb(0xFFC27A), 4, vec2(0.08f, 0.11f)) },
				{ "jarre", [](Canvas& c) { Beds(Rgb(0xA85A40), Rgb(0xE8A074), 5, 0.04f, 0.3f)(c); for (int i = 0; i < 24; ++i) { const float x = float(i) / 24.0f; c.Dab(vec2(x, 0.42f + 0.10f * std::sin(x * 18.85f)), vec2(0.05f), vec4(Rgb(0x2F5CE8), 1.0f)); c.Dab(vec2(x, 0.70f), vec2(0.04f, 0.03f), vec4(Rgb(0x4A2430), 0.9f)); } } },
				{ "jarre_dessus", Rings(Rgb(0x4A2430), Rgb(0xE8A074)) },
				{ "four_dessus", Rings(Rgb(0x7E2F1E), Rgb(0xFFB347)) },
				{ "four_cote", [](Canvas& c) { Beds(Rgb(0x2C2029), Rgb(0x6A4E58), 6, 0.05f, 0.5f)(c); for (int i = 0; i < 20; ++i) { const float a = 3.14159f * float(i) / 19.0f; c.Dab(vec2(0.5f - 0.30f * std::cos(a), 0.72f - 0.44f * std::sin(a)), vec2(0.06f), vec4(Rgb(0xFFB347), 1.0f)); } for (int i = 0; i < 5; ++i) c.Dab(vec2(0.5f, 0.72f - 0.07f * float(i)), vec2(0.20f - 0.03f * float(i), 0.06f), vec4(glm::mix(Rgb(0xFFE9A8), Rgb(0xE8502A), float(i) / 4.0f), 1.0f)); } },
				{ "nacre", Beds(Rgb(0xB9AEC9), Rgb(0xF3E9EE), 5, 0.20f, 0.5f) },
				{ "mue_cote", Hanging(vec3(0.62f), vec3(0.94f), Beds(Rgb(0xB9AEC9), Rgb(0xF3E9EE), 5, 0.20f, 0.5f)) },
				{ "brique_donjon", Masonry(Rgb(0x2C3347), Rgb(0x5B6A80)) },
				{ "porte_scellee", [](Canvas& c) { Masonry(Rgb(0x4A2F3E), Rgb(0x8C5A5E))(c); c.Dab(vec2(0.5f), vec2(0.30f), vec4(Rgb(0xD9A24A), 1.0f)); c.Dab(vec2(0.5f), vec2(0.21f), vec4(Rgb(0x4A2F3E), 1.0f)); c.Dab(vec2(0.5f, 0.45f), vec2(0.08f), vec4(Rgb(0xFFE2A0), 1.0f)); c.Dab(vec2(0.5f, 0.58f), vec2(0.04f, 0.10f), vec4(Rgb(0xFFE2A0), 1.0f)); } },
				{ "pointes", Beds(Rgb(0x3C4256), Rgb(0x7C869C), 4, 0.10f, 0.5f) },
				{ "nid", [](Canvas& c) { Loose(Rgb(0x2A1E33), Rgb(0x5A3F63), Rgb(0x8A5E8C), 16)(c); for (int i = 0; i < 4; ++i) { const vec2 at(i % 2 ? 0.70f : 0.30f, i / 2 ? 0.68f : 0.32f); c.Dab(at, vec2(0.15f), vec4(Rgb(0x1A1020), 1.0f)); c.Dab(at, vec2(0.09f), vec4(Rgb(0xFF6E8A), 1.0f)); } } },
				{ "coffre_cle", [](Canvas& c) { Planks()(c); c.Dab(vec2(0.5f), vec2(0.24f), vec4(Rgb(0xD9A24A), 1.0f)); c.Dab(vec2(0.5f, 0.45f), vec2(0.08f), vec4(Rgb(0x3A2436), 1.0f)); c.Dab(vec2(0.5f, 0.58f), vec2(0.04f, 0.10f), vec4(Rgb(0x3A2436), 1.0f)); } },
				{ "tresor", [](Canvas& c) { Masonry(Rgb(0x7A5A2A), Rgb(0xE0B050))(c); c.Dab(vec2(0.5f), vec2(0.26f), vec4(Rgb(0x3A2436), 1.0f)); c.Dab(vec2(0.5f), vec2(0.17f), vec4(Rgb(0x7FE6D8), 1.0f)); } },
				{ "mousse_creux", Scattered(Rgb(0x1F5560), Rgb(0x3E9C94), Rgb(0x9FF0D0), 7) },
				{ "mousse_creux_cote", [](Canvas& c) { Beds(Rgb(0x262A44), Rgb(0x4B5478), 5, 0.24f, 0.6f)(c); for (int i = 0; i < 26; ++i) { const float x = c.Dice().Unit(); c.Dab(vec2(x, 0.09f + 0.10f * c.Dice().Unit()), vec2(0.07f, 0.08f), vec4(glm::mix(Rgb(0x1F5560), Rgb(0x3E9C94), c.Dice().Unit()), 1.0f)); } } },
				{ "chapeau", Crop(Rgb(0x7D8FB0), Rgb(0xDCE6F4), 3, 0.62f, Rgb(0x58E0D8), 3, vec2(0.15f, 0.09f)) },
				{ "chapeau_pied", Bark(Rgb(0x8E93B8), Rgb(0xDDE3F2), 3, false) },
				{ "grand_chapeau", Loose(Rgb(0x2B7F9C), Rgb(0x4CC6CE), Rgb(0xE4FFF2), 12) },
				{ "cristal_creux", Loose(Rgb(0x5A5CC8), Rgb(0x86C8FA), Rgb(0xF2ECFF), 18) },
				{ "lampe_cristal", [](Canvas& c) { Masonry(Rgb(0x57506F), Rgb(0x9D95B6))(c); c.Dab(vec2(0.5f), vec2(0.40f), vec4(Rgb(0x86C8FA), 1.0f)); c.Dab(vec2(0.5f), vec2(0.27f), vec4(Rgb(0xF6F2FF), 1.0f)); } },
				{ "sable_os", Scattered(Rgb(0x8C7866), Rgb(0xC4AE92), Rgb(0xF2E6CC), 6) },
				{ "os_geant", [](Canvas& c) { c.Fill([&](vec2 p) { return Paint(Rgb(0xC9B797), Rgb(0xFFF9E8), 0.44f + 0.34f * c.Clouds(p, 5, 3) + 0.16f * c.Clouds(p, 16, 4, 2) + 0.10f * c.Grain(p)); }); for (int i = 0; i < 9; ++i) c.Dab(c.Anywhere(), vec2(0.022f, 0.034f), vec4(Rgb(0xA08B6C), 0.8f)); } },
				{ "ambre_bloc", Loose(Rgb(0xB8541C), Rgb(0xF8A63A), Rgb(0xFFEFB0), 14) },
				{ "brique_os", Masonry(Rgb(0x9C8A74), Rgb(0xEFE3CA)) },
				{ "lampe_ambre", [](Canvas& c) { Masonry(Rgb(0x9C8A74), Rgb(0xEFE3CA))(c); c.Dab(vec2(0.5f), vec2(0.40f), vec4(Rgb(0xF08C2C), 1.0f)); c.Dab(vec2(0.5f), vec2(0.27f), vec4(Rgb(0xFFE9A0), 1.0f)); } },
				{ "plumeau", Crop(Rgb(0x6F62A8), Rgb(0xE6DAFF), 7, 0.92f, Rgb(0xFFE9C0), 2, vec2(0.045f, 0.10f)) },
				{ "pli_dessus", Rings(Rgb(0x4A3F78), Rgb(0xC9BFFF)) },
				{ "pli_cote", [](Canvas& c) { Beds(Rgb(0x57506F), Rgb(0x9D95B6), 6, 0.05f, 0.5f)(c); for (int i = 0; i < 24; ++i) { const float t = float(i) / 23.0f; c.Dab(vec2(0.12f + 0.76f * t, 0.5f + 0.24f * std::sin(t * 9.42f)), vec2(0.055f, 0.055f), vec4(Rgb(0x9FF0E4), 1.0f)); } } },
				{ "thermelle_jeune", Crop(Rgb(0x3E7F62), Rgb(0x9BE0A4), 4, 0.50f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "thermelle_verte", Crop(Rgb(0x3E7F62), Rgb(0xC9E08A), 6, 0.80f, Rgb(0xB9C96A), 3, vec2(0.05f, 0.09f)) },
				{ "thermelle_mure", Crop(Rgb(0x8A5A3A), Rgb(0xF2B25E), 6, 0.85f, Rgb(0xF07A3C), 5, vec2(0.065f, 0.13f)) },
				{ "racine_jeune", Crop(Rgb(0x2F6E4C), Rgb(0x86D08A), 4, 0.45f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "racine_verte", Crop(Rgb(0x2F6E4C), Rgb(0x9ADC92), 6, 0.70f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "racine_mure", Crop(Rgb(0x2F6E4C), Rgb(0xA6E09A), 7, 0.72f, Rgb(0xE0485A), 3, vec2(0.10f, 0.12f)) },
				{ "courge_jeune", Crop(Rgb(0x4E7A34), Rgb(0xB4D468), 3, 0.40f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "courge_verte", Crop(Rgb(0x4E7A34), Rgb(0xB4D468), 5, 0.62f, Rgb(0x8FBF5A), 2, vec2(0.10f, 0.10f)) },
				{ "courge_mure", Crop(Rgb(0x4E7A34), Rgb(0xB4D468), 5, 0.66f, Rgb(0xF2C14A), 2, vec2(0.19f, 0.16f)) },
				{ "piment_jeune", Crop(Rgb(0x3E6A3A), Rgb(0x9CC86A), 3, 0.45f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "piment_verte", Crop(Rgb(0x3E6A3A), Rgb(0x9CC86A), 5, 0.75f, Rgb(0xC8D860), 3, vec2(0.05f, 0.12f)) },
				{ "piment_mure", Crop(Rgb(0x3E6A3A), Rgb(0x9CC86A), 5, 0.80f, Rgb(0xFF5A2A), 6, vec2(0.05f, 0.14f)) },
				{ "baie_jeune", Crop(Rgb(0x3C6478), Rgb(0x9CC4D4), 4, 0.40f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "baie_verte", Crop(Rgb(0x3C6478), Rgb(0x9CC4D4), 6, 0.60f, Rgb(0xB8D8E8), 4, vec2(0.06f, 0.06f)) },
				{ "baie_mure", Crop(Rgb(0x3C6478), Rgb(0x9CC4D4), 7, 0.66f, Rgb(0x5A7CFF), 7, vec2(0.075f, 0.075f)) },
				{ "marmite", Beds(Rgb(0x3E3A4C), Rgb(0x6C667E), 3, 0.05f, 0.4f) },
				{ "marmite_dessus", [](Canvas& c) { Beds(Rgb(0x3E3A4C), Rgb(0x6C667E), 3, 0.05f, 0.4f)(c); c.Dab(vec2(0.5f), vec2(0.40f), vec4(Rgb(0xD9793A), 1.0f)); for (int i = 0; i < 7; ++i) c.Dab(vec2(0.25f) + 0.5f * vec2(c.Dice().Unit(), c.Dice().Unit()), vec2(0.06f), vec4(i % 2 ? Rgb(0xFFC878) : Rgb(0xA8D878), 1.0f)); } },
				{ "perlune_jeune", Crop(Rgb(0x3A3560), Rgb(0x8E86C8), 3, 0.40f, vec3(0.0f), 0, vec2(0.0f)) },
				{ "perlune_verte", Crop(Rgb(0x3A3560), Rgb(0x9C94D8), 4, 0.65f, Rgb(0x6F68A8), 2, vec2(0.08f, 0.08f)) },
				{ "perlune_mure", Crop(Rgb(0x3A3560), Rgb(0xA79FE6), 4, 0.75f, Rgb(0xC9BFFF), 3, vec2(0.115f, 0.115f)) },
				{ "rangement_cote", [](Canvas& c) { Planks()(c); for (int shelf = 0; shelf < 3; ++shelf) { const float y = 0.20f + 0.30f * float(shelf); c.Dab(vec2(0.5f, y), vec2(0.40f, 0.10f), vec4(Rgb(0x3A2436), 1.0f)); for (int i = 0; i < 4; ++i) c.Dab(vec2(0.24f + 0.17f * float(i), y + 0.02f), vec2(0.06f, 0.07f), vec4(Rgb((i + shelf) % 3 == 0 ? 0xE9A85F : (i + shelf) % 3 == 1 ? 0x7F9FC0 : 0xB58AA8), 1.0f)); } } },
				{ "planches", Planks() },
				{ "tonneau_cote", [](Canvas& c) { Staves(c); } },
				{ "tonneau_face", [](Canvas& c)   // room for what it holds, in a frame
					{
						Staves(c);
						for (float y = 0.22f; y < 0.80f; y += 0.04f) for (float x = 0.22f; x < 0.80f; x += 0.04f) c.Dab(vec2(x, y), vec2(0.04f), vec4(Rgb(0x4A2E34), 1.0f));
						for (float y = 0.27f; y < 0.75f; y += 0.04f) for (float x = 0.27f; x < 0.75f; x += 0.04f) c.Dab(vec2(x, y), vec2(0.04f), vec4(Rgb(0xE4CFA4), 1.0f));
					} },
				{ "tonneau_bout", [](Canvas& c)
					{
						Planks()(c);
						for (float t = 0.03f; t < 1.0f; t += 0.04f) for (const vec2 at : { vec2(t, 0.05f), vec2(t, 0.95f), vec2(0.05f, t), vec2(0.95f, t) }) c.Dab(at, vec2(0.05f), vec4(Rgb(0x5A5168), 1.0f));
					} },
				{ "mangeoire", [](Canvas& c) { Planks()(c); for (const float x : { 0.16f, 0.84f }) for (float y = 0.0f; y < 1.0f; y += 0.04f) c.Dab(vec2(x, y), vec2(0.07f, 0.05f), vec4(Rgb(0x6B4440), 1.0f)); c.Dab(vec2(0.5f, 0.5f), vec2(0.17f, 0.17f), vec4(Rgb(0xF6C46A), 1.0f)); c.Dab(vec2(0.5f, 0.5f), vec2(0.09f, 0.09f), vec4(Rgb(0x6B4440), 1.0f)); } },
				{ "mangeoire_dessus", [](Canvas& c)
					{
						Planks()(c);
						for (float y = 0.18f; y < 0.84f; y += 0.05f) for (float x = 0.18f; x < 0.84f; x += 0.05f) c.Dab(vec2(x, y), vec2(0.05f), vec4(Rgb(0x4A2E34), 1.0f));
						for (int i = 0; i < 70; ++i) { const vec2 at = vec2(0.20f) + 0.60f * c.Anywhere(); c.Dab(at, vec2(0.05f, 0.022f), vec4(glm::mix(Rgb(0xC98F3C), Rgb(0xFFE08A), c.Dice().Unit()), 1.0f)); }
					} },
				{ "appareil", Masonry(Rgb(0x57506F), Rgb(0x9D95B6)) },
				{ "presse_dessus", Beds(Rgb(0x57506F), Rgb(0x9D95B6), 2, 0.05f, 0.5f) },
				{ "presse_cote", PressSide },
				{ "foyer_dessus", Rings(Rgb(0x57506F), Rgb(0x9D95B6)) },
				{ "foyer_cote", HearthSide },
				{ "vitrail", Glass },
				{ "lampion", Lantern },
				{ "cache", [](Canvas& c) { Masonry(Rgb(0x3A3350), Rgb(0x6F6590))(c); c.Dab(vec2(0.5f), vec2(0.24f, 0.24f), vec4(Rgb(0xE9A85F), 1.0f)); c.Dab(vec2(0.5f), vec2(0.15f, 0.15f), vec4(Rgb(0x2A2036), 1.0f)); c.Dab(vec2(0.5f), vec2(0.07f, 0.07f), vec4(Rgb(0x9FF0E4), 1.0f)); } },
				{ "reliquaire", [](Canvas& c) { Masonry(Rgb(0x3A3350), Rgb(0x6F6590))(c); for (int i = 0; i < 3; ++i) c.Dab(vec2(0.5f, 0.26f + 0.24f * float(i)), vec2(0.36f - 0.07f * float(i), 0.055f), vec4(Rgb(i == 1 ? 0xF08AA0 : 0xE9A85F), 1.0f)); } },
				{ "reliquaire_dessus", [](Canvas& c) { Rings(Rgb(0x3A3350), Rgb(0x8E86A8))(c); c.Dab(vec2(0.5f), vec2(0.17f, 0.17f), vec4(Rgb(0xF08AA0), 1.0f)); c.Dab(vec2(0.5f), vec2(0.08f, 0.08f), vec4(Rgb(0xFFE6C0), 1.0f)); } },
				{ "infusoir", [](Canvas& c) { Masonry(Rgb(0x57506F), Rgb(0x9D95B6))(c); c.Dab(vec2(0.5f, 0.5f), vec2(0.30f, 0.34f), vec4(Rgb(0x2A2036), 1.0f)); c.Dab(vec2(0.5f, 0.62f), vec2(0.23f, 0.19f), vec4(Rgb(0x7FE0B0), 1.0f)); c.Dab(vec2(0.44f, 0.36f), vec2(0.06f, 0.05f), vec4(Rgb(0xBFF1EA), 1.0f)); c.Dab(vec2(0.58f, 0.28f), vec2(0.04f, 0.04f), vec4(Rgb(0xBFF1EA), 1.0f)); } },
				{ "infusoir_dessus", [](Canvas& c) { Rings(Rgb(0x57506F), Rgb(0x9D95B6))(c); c.Dab(vec2(0.5f), vec2(0.27f, 0.27f), vec4(Rgb(0x7FE0B0), 1.0f)); c.Dab(vec2(0.43f, 0.44f), vec2(0.09f, 0.07f), vec4(Rgb(0xBFF1EA), 1.0f)); } },
				{ "borne", [](Canvas& c) { Beds(Rgb(0x35304E), Rgb(0x6E6A9A), 4, 0.05f, 0.5f)(c); for (int i = 0; i < 3; ++i) c.Dab(vec2(0.5f, 0.28f + 0.22f * float(i)), vec2(0.10f + 0.09f * float(i), 0.045f), vec4(Rgb(0x8FF0E0), 1.0f)); } },
				{ "borne_dessus", [](Canvas& c) { Rings(Rgb(0x35304E), Rgb(0x6E6A9A))(c); c.Dab(vec2(0.5f), vec2(0.20f), vec4(Rgb(0x8FF0E0), 1.0f)); c.Dab(vec2(0.5f), vec2(0.10f), vec4(Rgb(0xF2FFFA), 1.0f)); } },
				{ "trempoir", [](Canvas& c) { Beds(Rgb(0x3E4A66), Rgb(0x8FA6C4), 4, 0.05f, 0.5f)(c); c.Dab(vec2(0.5f, 0.42f), vec2(0.30f, 0.05f), vec4(Rgb(0xFFB26A), 1.0f)); } },
				{ "trempoir_dessus", [](Canvas& c) { Rings(Rgb(0x3E4A66), Rgb(0x8FA6C4))(c); c.Dab(vec2(0.5f, 0.5f), vec2(0.34f, 0.08f), vec4(Rgb(0x2A2036), 1.0f)); c.Dab(vec2(0.5f, 0.5f), vec2(0.28f, 0.04f), vec4(Rgb(0xFFB26A), 1.0f)); } },
				{ "marqueterie", [](Canvas& c)
					{
						// Lozenges of every bed, one within the other.
						c.Fill([&](vec2 p)
						{
							const vec2 q = glm::abs(p - 0.5f) * 2.0f;
							static const vec3 beds[] = { Rgb(0xF3E9EE), Rgb(0xE0A53A), Rgb(0xB86F74), Rgb(0x5B86A3), Rgb(0x57506F), Rgb(0xEBBE78), Rgb(0x8E86A8) };
							const float ring = (q.x + q.y) * 3.4f;
							return vec4(beds[std::min(int(ring), 6)] * (glm::fract(ring) < 0.14f ? 0.72f : 1.0f - 0.1f * c.Clouds(p, 8, 8)), 1.0f);
						});
					} },
				{ "convoyeur_0", Belt(0, Rgb(0x33293F), Rgb(0x8FC7C0)) }, { "convoyeur_1", Belt(1, Rgb(0x33293F), Rgb(0x8FC7C0)) }, { "convoyeur_2", Belt(2, Rgb(0x33293F), Rgb(0x8FC7C0)) }, { "convoyeur_3", Belt(3, Rgb(0x33293F), Rgb(0x8FC7C0)) },
				{ "trieur_0", Belt(0, Rgb(0x33293F), Rgb(0xE9B45F)) }, { "trieur_1", Belt(1, Rgb(0x33293F), Rgb(0xE9B45F)) }, { "trieur_2", Belt(2, Rgb(0x33293F), Rgb(0xE9B45F)) }, { "trieur_3", Belt(3, Rgb(0x33293F), Rgb(0xE9B45F)) },
				{ "tireur_0", Belt(0, Rgb(0x6A4152), Rgb(0xF2907A)) }, { "tireur_1", Belt(1, Rgb(0x6A4152), Rgb(0xF2907A)) }, { "tireur_2", Belt(2, Rgb(0x6A4152), Rgb(0xF2907A)) }, { "tireur_3", Belt(3, Rgb(0x6A4152), Rgb(0xF2907A)) },
				{ "fabricant_0", Belt(0, Rgb(0x2F4660), Rgb(0xFFD98A)) }, { "fabricant_1", Belt(1, Rgb(0x2F4660), Rgb(0xFFD98A)) }, { "fabricant_2", Belt(2, Rgb(0x2F4660), Rgb(0xFFD98A)) }, { "fabricant_3", Belt(3, Rgb(0x2F4660), Rgb(0xFFD98A)) },
				{ "rail", Beds(Rgb(0x5A5068), Rgb(0xB4A8C0), 4, 0.02f, 0.3f) },
				{ "rail_vif", Beds(Rgb(0x2F8F86), Rgb(0xA8FFF0), 4, 0.02f, 0.3f) },
				{ "arroseur", [](Canvas& c) { Rings(Rgb(0x35506E), Rgb(0x9CC8E4))(c); for (int i = 0; i < 8; ++i) { const float turn = 0.7854f * float(i); c.Dab(vec2(0.5f) + 0.32f * vec2(std::cos(turn), std::sin(turn)), vec2(0.045f), vec4(Rgb(0x1E2C46), 1.0f)); } c.Dab(vec2(0.5f), vec2(0.13f), vec4(Rgb(0xE8C27C), 1.0f)); c.Dab(vec2(0.5f), vec2(0.07f), vec4(Rgb(0x6FE4E8), 1.0f)); } },
				{ "moissonneur", Rings(Rgb(0x3C5A48), Rgb(0xB8E0A0)) },
				{ "machine", [](Canvas& c) { Beds(Rgb(0x4B3F58), Rgb(0x8E7F96), 4, 0.02f, 0.5f)(c); for (int i = 0; i < 4; ++i) c.Dab(vec2(0.125f + 0.25f * float(i), 0.14f), vec2(0.05f), vec4(Rgb(0xD9B27C), 1.0f)); } },
				{ "fil", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x6C4FA8), Rgb(0xC9A2FF), c.Clouds(p, 5, 5)), 1.0f); }); } },
				{ "noyau", [](Canvas& c) { Beds(Rgb(0x3A2F55), Rgb(0x6E5A96), 4, 0.02f, 0.4f)(c); c.Dab(vec2(0.5f), vec2(0.36f), vec4(Rgb(0x241A3A), 1.0f)); c.Dab(vec2(0.5f), vec2(0.27f), vec4(Rgb(0x9A6CF0), 1.0f)); c.Dab(vec2(0.46f, 0.44f), vec2(0.13f), vec4(Rgb(0xF1E2FF), 1.0f)); } },
				{ "terminal", [](Canvas& c) { Beds(Rgb(0x4B3F58), Rgb(0x8E7F96), 4, 0.02f, 0.5f)(c); c.Fill([base = c.Pixels()](vec2 p) { const auto& own = base[std::size_t(int(p.y * float(kTileSize))) * kTileSize + std::size_t(int(p.x * float(kTileSize)))]; vec3 color(float(own.R) / 255.0f, float(own.G) / 255.0f, float(own.B) / 255.0f); if (p.x > 0.14f && p.x < 0.86f && p.y > 0.16f && p.y < 0.80f) { const vec2 cell = glm::fract((p - vec2(0.14f, 0.16f)) * vec2(4.0f / 0.72f, 3.0f / 0.64f)); color = cell.x > 0.2f && cell.x < 0.8f && cell.y > 0.2f && cell.y < 0.8f ? Rgb(0xB99CFF) : Rgb(0x2A1F45); } return vec4(color, 1.0f); }); } },
				{ "souffleur", [](Canvas& c) { Rings(Rgb(0x3A3550), Rgb(0xBFD8FF))(c); c.Dab(vec2(0.5f), vec2(0.12f), vec4(Rgb(0xF2FAFF), 1.0f)); } },
				{ "tremplin", Rings(Rgb(0xC9566A), Rgb(0xFFC3A8)) },
				{ "ascenseur", [](Canvas& c) { Rings(Rgb(0x2F4A5C), Rgb(0x9FF0E4))(c); } },
				{ "chantepierre", Seams(Rgb(0x3B7F86)) },
				{ "chantepierre_vive", Seams(Rgb(0xA8FFF0)) },
				{ "lueur_verte", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x6FD9CC), Rgb(0xD6FFF6), c.Clouds(p, 5, 5)), 1.0f); }); } },
				{ "muette", [](Canvas& c) { Beds(Rgb(0x3A3350), Rgb(0x6F6590), 5, 0.10f, 0.5f)(c); c.Dab(vec2(0.5f), vec2(0.20f, 0.20f), vec4(Rgb(0xE9764A), 1.0f)); c.Dab(vec2(0.5f), vec2(0.12f, 0.12f), vec4(Rgb(0x2A2036), 1.0f)); } },
				{ "muette_dessus", Rings(Rgb(0x3A3350), Rgb(0xE9764A)) },
				{ "lampe", Panes(Rgb(0x4B5478), Rgb(0x7D88A8)) },
				{ "lampe_vive", Panes(Rgb(0xFFC46A), Rgb(0xFFF6D8)) },
				{ "volet", [](Canvas& c) { Planks()(c); for (int i = 0; i < 5; ++i) c.Dab(vec2(0.5f, 0.12f + 0.19f * float(i)), vec2(0.44f, 0.022f), vec4(Rgb(0x57384A), 1.0f)); } },
				{ "porte_haut", DoorHalf(true) },
				{ "porte_bas", DoorHalf(false) },
				{ "echelle", Ladder },
				{ "osier", Wicker },
				{ "drap", [](Canvas& c) { c.Fill([&](vec2 p) { const vec2 q = glm::fract(p * 4.0f); return vec4(Rgb(q.x < 0.25f || q.y < 0.25f ? (q.x < 0.25f && q.y < 0.25f ? 0xF4D7C0 : 0x8FB0BE) : 0x4F7F9E) * (0.88f + 0.16f * c.Clouds(p, 5, 5)), 1.0f); }); } },   // the same whichever way it is turned
				{ "oreiller", Plaster(Rgb(0xF6EDE2)) },
				{ "panneau", [](Canvas& c) { Planks()(c); for (int i = 0; i < 3; ++i) c.Dab(vec2(0.5f, 0.15f + 0.13f * float(i)), vec2(0.34f - 0.06f * float(i), 0.03f), vec4(Rgb(0x57384A), 1.0f)); } },
				{ "ratelier", [](Canvas& c)   // three blades against the boards
				{
					Planks()(c);
					for (int i = 0; i < 3; ++i)
					{
						const float x = 0.24f + 0.26f * float(i);
						c.Dab(vec2(x, 0.38f), vec2(0.045f, 0.26f), vec4(Rgb(0xC9CEDD), 1.0f));
						c.Dab(vec2(x, 0.66f), vec2(0.10f, 0.03f), vec4(Rgb(0xE0A14A), 1.0f));
						c.Dab(vec2(x, 0.77f), vec2(0.035f, 0.09f), vec4(Rgb(0x57384A), 1.0f));
					}
				} },
				{ "enseigne", [](Canvas& c)   // a small house
				{
					Planks()(c);
					for (int i = 0; i < 5; ++i) c.Dab(vec2(0.5f, 0.14f + 0.06f * float(i)), vec2(0.07f + 0.065f * float(i), 0.035f), vec4(Rgb(0xD9694A), 1.0f));
					for (int i = 0; i < 4; ++i) c.Dab(vec2(0.5f, 0.48f + 0.08f * float(i)), vec2(0.24f, 0.05f), vec4(Rgb(0xF6E3C0), 1.0f));
					for (int i = 0; i < 3; ++i) c.Dab(vec2(0.5f, 0.58f + 0.06f * float(i)), vec2(0.07f, 0.04f), vec4(Rgb(0x57384A), 1.0f));
				} },
				{ "bibliotheque", Books },
				{ "bougie", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(p.y < 0.60f ? glm::mix(Rgb(0xFFF6D8), Rgb(0xFF9E3A), p.y / 0.60f) : Rgb(0xF2E3CC) * (0.9f + 0.1f * c.Clouds(p, 5, 5)), 1.0f); }); } },
				{ "bougie_dessus", Plaster(Rgb(0xFFF0C0)) },
				{ "cendre", Scattered(Rgb(0x3A3540), Rgb(0x5E5664), Rgb(0x8A7F8C), 6) },
				{ "basalte", Bark(Rgb(0x2B2A38), Rgb(0x56546A), 4, false) },
				{ "basalte_coupe", Rings(Rgb(0x2B2A38), Rgb(0x5C5A70)) },
				{ "etoile", Vein(Beds(Rgb(0x5C76B8), Rgb(0xA9C8F6), 4, 0.3f, 0.7f), Rgb(0xFFFFFF), Rgb(0xDDF0FF), 12) },
				{ "lampe_etoile", Panes(Rgb(0x9FC4F2), Rgb(0xF6FBFF)) },
				{ "brasier", Vein(Beds(Rgb(0x2B2430), Rgb(0x4A3A44), 4, 0.3f, 0.7f), Rgb(0xFFE08A), Rgb(0xE8502A), 7) },
				{ "glace", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x8FC4E6), Rgb(0xDDF3FF), c.Clouds(p, 3, 4) * 0.7f + c.Clouds(p, 9, 9, 1) * 0.3f), 1.0f); }); for (int i = 0; i < 20; ++i) { const float t = float(i) / 19.0f; c.Dab(vec2(0.1f + 0.5f * t, 0.2f + 0.6f * t), vec2(0.025f), vec4(Rgb(0xFFFFFF), 0.7f)); } } },
				{ "sel", Scattered(Rgb(0xD8CFD6), Rgb(0xFBF6F2), Rgb(0xFFFFFF), 6) },
				{ "cristal_sel", Vein(Loose(Rgb(0xD9A9B8), Rgb(0xF6D9DE), Rgb(0xFFFFFF), 3), Rgb(0xFFFFFF), Rgb(0xF29FB4), 6) },
				{ "ombelle_pied", Bark(Rgb(0xB9A6C9), Rgb(0xEDE2F2), 5, false) },
				{ "ombelle_coupe", Rings(Rgb(0xB9A6C9), Rgb(0xF3EAF6)) },
				{ "ombelle", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x2F7F86), Rgb(0x58B7AE), c.Clouds(p, 4, 4)), 1.0f); }); for (int i = 0; i < 4; ++i) c.Dab(c.Anywhere(), vec2(0.07f + 0.05f * c.Dice().Unit()), vec4(Rgb(0xD9F6E0), 0.95f)); } },
				{ "ombelle_dessous", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x9E86B8), Rgb(0xE6D6F0), glm::fract(p.x * 8.0f)), 1.0f); }); } },
				{ "fleur_cendre", Crop(Rgb(0x4A3A44), Rgb(0x9A6A5A), 5, 0.75f, Rgb(0xFF8A3A), 4, vec2(0.09f, 0.09f)) },
				{ "fougere_givre", Blades(Rgb(0x7FA9C9), Rgb(0xF0FAFF), 9, 0.85f) },
				{ "bouton_spore", Crop(Rgb(0xB9A6C9), Rgb(0xEDE2F2), 3, 0.55f, Rgb(0x6FE0C8), 3, vec2(0.13f, 0.08f)) },
				{ "fleur_cime", [](Canvas& c)
				{
					// Low leaves, and flowers of six pale petals around a violet heart.
					Blades(Rgb(0x4E7F6C), Rgb(0x9CC7A2), 7, 0.45f)(c);
					for (const vec2 at : { vec2(0.30f, 0.44f), vec2(0.70f, 0.38f), vec2(0.50f, 0.62f) })
					{
						for (int i = 0; i < 6; ++i) c.Dab(at + vec2(std::cos(float(i) * 1.0472f), std::sin(float(i) * 1.0472f)) * 0.085f, vec2(0.050f), vec4(i % 2 ? Rgb(0xFFF8EC) : Rgb(0xE2DAF4), 1.0f));
						c.Dab(at, vec2(0.050f), vec4(Rgb(0x8A5FC4), 1.0f));
						c.Dab(at - 0.012f, vec2(0.024f), vec4(Rgb(0xFFD98A), 1.0f));
					}
				} },
				{ "paille", Beds(Rgb(0xB98A3E), Rgb(0xF4D58A), 9, 0.05f, 0.55f) },
				{ "visage", [](Canvas& c)   // stitched on straw, in the middle: only the head shows it
				{
					Beds(Rgb(0xB98A3E), Rgb(0xF4D58A), 9, 0.05f, 0.55f)(c);
					const vec4 ink(Rgb(0x3A2438), 1.0f);
					for (const float x : { 0.42f, 0.58f }) c.Dab(vec2(x, 0.37f), vec2(0.032f, 0.036f), ink);
					for (int i = 0; i < 5; ++i) c.Dab(vec2(0.42f + 0.04f * float(i), i & 1 ? 0.50f : 0.48f), vec2(0.022f, 0.018f), ink);
				} },
				{ "cible", [](Canvas& c)   // rings on the straw, where the body of the dummy is
				{
					Beds(Rgb(0xB98A3E), Rgb(0xF4D58A), 9, 0.05f, 0.55f)(c);
					const vec2 middle(0.5f, 0.515f);
					for (const auto& [wide, color] : { std::pair{ 0.21f, Rgb(0xB8433C) }, { 0.155f, Rgb(0xFFF1D6) }, { 0.10f, Rgb(0xB8433C) }, { 0.045f, Rgb(0xFFF1D6) } }) c.Dab(middle, vec2(wide), vec4(color, 1.0f));
				} },
				{ "touffe_cime", Blades(Rgb(0x7E7A5C), Rgb(0xD9D09A), 10, 0.70f) },
				{ "toison", [](Canvas& c) { c.Fill([&](vec2 p) { const vec2 cell = glm::fract(p * 5.0f + vec2(glm::fract(std::floor(p.y * 5.0f) * 0.5f), 0.0f)) - 0.5f; return vec4(vec3(1.0f - 0.42f * glm::smoothstep(0.25f, 0.62f, glm::length(cell))) * (0.94f + 0.06f * c.Clouds(p, 6, 6)), 1.0f); }); } },
				{ "longue_vue", [](Canvas& c) { Beds(Rgb(0xA8743A), Rgb(0xF2C878), 5, 0.04f, 0.4f)(c); for (const float y : { 0.12f, 0.88f }) for (float x = 0.05f; x < 1.0f; x += 0.1f) c.Dab(vec2(x, y), vec2(0.06f, 0.05f), vec4(Rgb(0x5B4270), 1.0f)); } },
				{ "ecaille", Beds(vec3(0.62f), vec3(1.0f), 4, 0.10f, 0.5f) },
				{ "peau", [](Canvas& c) { c.Fill([&](vec2 p) { return Paint(vec3(0.80f), vec3(1.0f), 0.25f + c.Clouds(p, 3, 4) * 0.75f, 4); }); } },
				{ "dalle", Beds(vec3(0.42f), vec3(0.95f), 6, 0.22f, 0.9f) },
				{ "toile", [](Canvas& c) { c.Fill([&](vec2 p) { const vec2 thread = glm::fract(p * 8.0f); const bool over = (int(p.x * 8.0f) + int(p.y * 8.0f)) % 2 == 0; const float bulge = over ? thread.x : thread.y; return vec4(vec3(0.80f + 0.14f * std::sin(bulge * 3.14159f) + 0.10f * (c.Clouds(p, 4, 9) - 0.5f)), 1.0f); }); } },
				{ "lueur", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(vec3(0.82f + 0.18f * c.Clouds(p, 5, 5)), 1.0f); }); } },
				{ "eau", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x2E8E9E), Rgb(0x6FD0CB), c.Clouds(p, 4, 7) * 0.7f + c.Clouds(p, 9, 14, 1) * 0.3f), 0.72f); }); } },
			};
			return painters;
		}
	}

	TilePixels PaintTile(const std::string& name, std::uint32_t seed)
	{
		// A mineral is painted over the very tile of its rock: the beds go on from one block to the next.
		const std::size_t in = name.find('@');
		const std::string base = in == std::string::npos ? name : name.substr(in + 1);
		std::uint32_t mixed = seed;
		for (char letter : base) mixed = mixed * 31u + std::uint8_t(letter);
		Canvas canvas(mixed);
		if (in != std::string::npos)
			for (const Mineral& mineral : kMinerals)
				if (const auto rock = Painters().find(base); rock != Painters().end() && name.compare(0, in, mineral.Key) == 0)
				{
					rock->second(canvas);
					canvas.Dull();
					Vein([](Canvas&) {}, Rgb(mineral.Core), Rgb(mineral.Edge), mineral.Bunches, 1 + int(&mineral - kMinerals) * 3)(canvas);
					return canvas.Pixels();
				}
		for (const PaintColor& color : kPaintColors)
		{
			if (name == std::string("enduit_") + color.Key) { Plaster(Rgb(color.Rgb))(canvas); return canvas.Pixels(); }
			if (name == std::string("laine_") + color.Key) { Woven(Rgb(color.Rgb))(canvas); return canvas.Pixels(); }
			if (name == std::string("verre_") + color.Key) { Stained(Rgb(color.Rgb))(canvas); return canvas.Pixels(); }
		}
		const auto it = Painters().find(name);
		if (it != Painters().end()) it->second(canvas);
		else canvas.Fill([](vec2 p) { return int(p.x * 4.0f) % 2 == int(p.y * 4.0f) % 2 ? vec4(1.0f, 0.4f, 0.0f, 1.0f) : vec4(0.1f, 0.1f, 0.1f, 1.0f); });   // unknown: hard to miss
		return canvas.Pixels();
	}
}
