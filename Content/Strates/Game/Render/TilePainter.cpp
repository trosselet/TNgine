#include "TilePainter.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include <glm/glm.hpp>

#include <Game/Base/Noise.h>
#include <Game/Blocks/GameBlocks.h>

namespace Strates
{
	namespace
	{
		using glm::vec2, glm::vec3, glm::vec4;

		constexpr vec3 Rgb(int hex) { return vec3(float((hex >> 16) & 255), float((hex >> 8) & 255), float(hex & 255)) / 255.0f; }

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

		// Rock laid down in wavy beds: the look the game is named after.
		Painter Beds(vec3 dark, vec3 light, int beds, float wave, float contrast)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const float bend = (c.Clouds(p, 3, 3) - 0.5f) * wave;
					const float level = (p.y + bend) * float(beds);
					const float bed = level - std::floor(level);
					const int number = (int(std::floor(level)) % beds + beds) % beds;
					const float tone = float(HashCell(number, 5, 1, 77) & 255) / 255.0f;
					float shade = 0.5f + (tone - 0.5f) * contrast + (c.Clouds(p, 8, 5, 2) - 0.5f) * 0.35f;
					shade -= glm::smoothstep(0.80f, 1.0f, bed) * 0.30f;   // the joint under each bed
					shade += (1.0f - glm::smoothstep(0.0f, 0.22f, bed)) * 0.16f;
					return vec4(glm::mix(dark, light, glm::clamp(shade, 0.0f, 1.0f)), 1.0f);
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

		// Loose ground: clumps and a few pebbles.
		Painter Loose(vec3 dark, vec3 light, vec3 pebble, int pebbles)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p) { return vec4(glm::mix(dark, light, c.Clouds(p, 5, 5) * 0.55f + c.Clouds(p, 13, 13, 1) * 0.3f + c.Grain(p) * 0.15f), 1.0f); });
				for (int i = 0; i < pebbles; ++i)
				{
					const vec2 at = c.Anywhere();
					const float size = 0.03f + c.Dice().Unit() * 0.035f;
					c.Dab(at + vec2(0.0f, 0.02f), vec2(size * 1.3f, size), vec4(dark * 0.8f, 0.6f));
					c.Dab(at, vec2(size * 1.3f, size), vec4(pebble, 0.85f));
				}
			};
		}

		// A mineral grown in rock: faceted shards in bunches.
		Painter Vein(Painter rock, vec3 core, vec3 edge, int bunches)
		{
			return [=](Canvas& c)
			{
				rock(c);
				for (int i = 0; i < bunches; ++i)
				{
					const vec2 at = c.Anywhere();
					for (int k = 0; k < 4; ++k)
					{
						const vec2 shard = at + (c.Anywhere() - 0.5f) * 0.2f;
						const float tall = 0.05f + c.Dice().Unit() * 0.07f;
						c.Dab(shard + vec2(0.015f), vec2(0.045f, tall), vec4(edge * 0.45f, 0.7f));
						c.Dab(shard, vec2(0.038f, tall), vec4(edge, 1.0f));
						c.Dab(shard - vec2(0.01f, 0.015f), vec2(0.016f, tall * 0.6f), vec4(core, 1.0f));
					}
				}
			};
		}

		// Short curved strokes over a base: moss, leaves, frost.
		Painter Strokes(vec3 dark, vec3 light, int count, vec2 size)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p) { return vec4(glm::mix(dark, light, 0.25f + c.Clouds(p, 4, 4) * 0.4f), 1.0f); });
				for (int i = 0; i < count; ++i) c.Dab(c.Anywhere(), size * (0.7f + c.Dice().Unit() * 0.6f), vec4(glm::mix(dark, light, c.Dice().Unit()), 0.75f));
			};
		}

		// The side of a covered block: the cover hangs over the ground in uneven drips.
		Painter Hanging(vec3 coverDark, vec3 coverLight, bool tinted)
		{
			return [=](Canvas& c)
			{
				Loose(Rgb(0x4A3144), Rgb(0x6E4A5E), Rgb(0x9A7886), 5)(c);
				const TilePixels ground = c.Pixels();
				c.Fill([&](vec2 p)
				{
					const Pixel& g = ground[std::size_t(p.y * kTileSize) * kTileSize + std::size_t(p.x * kTileSize)];
					const vec3 soil = vec3(g.R, g.G, g.B) / 255.0f;
					const float reach = 0.16f + c.Clouds(vec2(p.x, 0.0f), 9, 1, 4) * 0.26f;
					if (p.y > reach + 0.05f) return vec4(soil, 1.0f);
					if (p.y > reach) return vec4(soil * 0.6f, 1.0f);
					vec3 cover = glm::mix(coverDark, coverLight, 0.3f + c.Clouds(p, 10, 6, 3) * 0.6f);
					if (tinted) cover = cover * vec3(0.45f, 0.80f, 0.68f);   // sides keep one colour: their ground is not tinted
					return vec4(cover, 1.0f);
				});
			};
		}

		Painter Rings(vec3 dark, vec3 light)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const float r = glm::length(p - 0.5f) * 2.0f + (c.Clouds(p, 4, 4) - 0.5f) * 0.22f;
					if (r > 0.98f) return vec4(dark * 0.75f, 1.0f);
					return vec4(glm::mix(dark, light, 0.5f + 0.4f * std::sin(r * 24.0f) + (c.Grain(p) - 0.5f) * 0.15f), 1.0f);
				});
			};
		}

		Painter Bark(vec3 dark, vec3 light, int bands, bool across)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const vec2 q = across ? vec2(p.y, p.x) : p;   // across: rings around the trunk
					const float bend = (c.Clouds(p, 4, 4) - 0.5f) * 0.12f;
					const float stripe = 0.5f + 0.5f * std::sin((q.x + bend) * 6.28318f * float(bands));
					return vec4(glm::mix(dark, light, stripe * 0.65f + c.Clouds(p, 12, 12, 1) * 0.35f), 1.0f);
				});
			};
		}

		Painter Planks()
		{
			return [](Canvas& c)
			{
				const vec3 dark = Rgb(0xB98468), light = Rgb(0xE9BE96);
				c.Fill([&](vec2 p)
				{
					const float row = p.y * 3.0f;
					const int board = int(row);
					const float in = row - float(board);
					const float grain = c.Clouds(vec2(p.x, p.y), 3, 24, std::uint32_t(board));
					vec3 color = glm::mix(dark, light, 0.25f + 0.5f * grain + 0.12f * float(board));
					if (in < 0.09f) color = color * 1.12f;
					if (in > 0.91f) color = color * 0.55f;
					const float peg = glm::length((vec2(std::fmod(p.x + float(board) * 0.37f, 1.0f), in) - vec2(0.12f, 0.5f)) * vec2(1.0f, 0.33f));
					if (peg < 0.05f) color = dark * 0.55f;
					return vec4(color, 1.0f);
				});
			};
		}

		// Stones of uneven widths, bedded like the rock they come from.
		Painter Masonry(vec3 dark, vec3 light)
		{
			return [=](Canvas& c)
			{
				c.Fill([&](vec2 p)
				{
					const float row = p.y * 4.0f;
					const int course = int(row);
					const float shift = float(HashCell(course, 1, 0, 3) & 7) / 8.0f;
					const float along = std::fmod(p.x + shift, 1.0f) * 2.0f;
					const float cut = 0.7f + float(HashCell(course, 2, 0, 3) & 7) * 0.08f;
					const int stone = along < cut ? 0 : 1;
					const float edge = std::min({ along, std::abs(along - cut), 2.0f - along, (row - float(course)) * 0.5f, (1.0f - row + float(course)) * 0.5f });
					const float tone = float(HashCell(course, stone, 4, 3) & 255) / 255.0f;
					vec3 color = glm::mix(dark, light, 0.25f + tone * 0.45f + c.Clouds(p, 10, 10) * 0.3f);
					if (edge < 0.05f) color = dark * 0.6f;
					return vec4(color, 1.0f);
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
				// Overlapping flat scales, like stacked slates; gaps let the light through.
				c.Fill([](vec2) { return vec4(0.30f, 0.30f, 0.30f, 0.0f); });
				for (int i = 0; i < 46; ++i)
				{
					const vec2 at = c.Anywhere();
					const float tone = 0.55f + c.Dice().Unit() * 0.40f;
					c.Dab(at + vec2(0.0f, 0.025f), vec2(0.11f, 0.06f), vec4(vec3(tone * 0.6f), 1.0f));
					c.Dab(at, vec2(0.105f, 0.05f), vec4(vec3(tone), 1.0f));
				}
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

		const std::unordered_map<std::string, Painter>& Painters()
		{
			static const Painter schist = Beds(Rgb(0x57506F), Rgb(0x8E86A8), 6, 0.20f, 0.55f);
			static const std::unordered_map<std::string, Painter> painters = {
				{ "fondement", Beds(Rgb(0x15131F), Rgb(0x3A3350), 3, 0.5f, 1.0f) },
				{ "nuitee", Beds(Rgb(0x262A44), Rgb(0x4B5478), 5, 0.24f, 0.6f) },
				{ "schiste", schist },
				{ "ocrelle", Beds(Rgb(0xB8783F), Rgb(0xEBBE78), 8, 0.12f, 0.7f) },
				{ "rosepierre", Beds(Rgb(0xB86F74), Rgb(0xF0B9AE), 5, 0.16f, 0.6f) },
				{ "bleuargile", Beds(Rgb(0x5B86A3), Rgb(0x9CC4D3), 4, 0.10f, 0.4f) },
				{ "terreau", Loose(Rgb(0x4A3144), Rgb(0x6E4A5E), Rgb(0x9A7886), 7) },
				{ "tapis_dessus", Strokes(vec3(0.62f), vec3(0.98f), 60, vec2(0.05f, 0.09f)) },
				{ "tapis_cote", Hanging(vec3(0.62f), vec3(0.98f), true) },
				{ "poudrelle", Loose(Rgb(0xE79C7D), Rgb(0xFBD3B4), Rgb(0xFFF0DE), 4) },
				{ "givrine", Strokes(Rgb(0xC3CCEA), Rgb(0xF6F8FF), 40, vec2(0.09f, 0.05f)) },
				{ "givrine_cote", Hanging(Rgb(0xC3CCEA), Rgb(0xF6F8FF), false) },
				{ "braisite", Vein(schist, Rgb(0xFFD27A), Rgb(0xD9492F), 3) },
				{ "verdine", Vein(schist, Rgb(0xC9FFD9), Rgb(0x2FA27A), 3) },
				{ "ferrane", Vein(schist, Rgb(0xF4E7DA), Rgb(0xA3887C), 4) },
				{ "luminelle", Vein(Beds(Rgb(0x262A44), Rgb(0x4B5478), 5, 0.24f, 0.6f), Rgb(0xFFFFFF), Rgb(0x7FD6FF), 6) },
				{ "lamellier_ecorce", Bark(Rgb(0xA98C86), Rgb(0xF0DCCB), 4, true) },
				{ "lamellier_coupe", Rings(Rgb(0xC08C70), Rgb(0xF1CCA4)) },
				{ "lamelles", Leaves() },
				{ "flutier_ecorce", Bark(Rgb(0x2C5A60), Rgb(0x5E9C94), 5, false) },
				{ "flutier_coupe", Rings(Rgb(0x2C5A60), Rgb(0x9FD0BE)) },
				{ "bulbe", Bulb },
				{ "frisette", Blades(vec3(0.55f), vec3(1.0f), 8, 0.92f) },
				{ "clochelume", Bell },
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
				{ "cobalt", Vein(Beds(Rgb(0x9A4E3A), Rgb(0xE0976A), 4, 0.10f, 0.5f), Rgb(0xCFE4FF), Rgb(0x2F5CE8), 5) },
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
				{ "mue_cote", [](Canvas& c) { Beds(Rgb(0xB9AEC9), Rgb(0xF3E9EE), 5, 0.20f, 0.5f)(c); for (int i = 0; i < 12; ++i) c.Dab(vec2((float(i) + 0.5f) / 12.0f, 0.02f), vec2(0.07f, 0.08f + 0.12f * c.Dice().Unit()), vec4(Rgb(0xA99AD0), 1.0f)); } },
				{ "aurine", Vein(Beds(Rgb(0xB9AEC9), Rgb(0xF3E9EE), 5, 0.20f, 0.5f), Rgb(0xFFF2B0), Rgb(0xE0A53A), 4) },
				{ "brique_donjon", Masonry(Rgb(0x2C3347), Rgb(0x5B6A80)) },
				{ "porte_scellee", [](Canvas& c) { Masonry(Rgb(0x4A2F3E), Rgb(0x8C5A5E))(c); c.Dab(vec2(0.5f), vec2(0.30f), vec4(Rgb(0xD9A24A), 1.0f)); c.Dab(vec2(0.5f), vec2(0.21f), vec4(Rgb(0x4A2F3E), 1.0f)); c.Dab(vec2(0.5f, 0.45f), vec2(0.08f), vec4(Rgb(0xFFE2A0), 1.0f)); c.Dab(vec2(0.5f, 0.58f), vec2(0.04f, 0.10f), vec4(Rgb(0xFFE2A0), 1.0f)); } },
				{ "pointes", Beds(Rgb(0x3C4256), Rgb(0x7C869C), 4, 0.10f, 0.5f) },
				{ "nid", [](Canvas& c) { Loose(Rgb(0x2A1E33), Rgb(0x5A3F63), Rgb(0x8A5E8C), 16)(c); for (int i = 0; i < 4; ++i) { const vec2 at(i % 2 ? 0.70f : 0.30f, i / 2 ? 0.68f : 0.32f); c.Dab(at, vec2(0.15f), vec4(Rgb(0x1A1020), 1.0f)); c.Dab(at, vec2(0.09f), vec4(Rgb(0xFF6E8A), 1.0f)); } } },
				{ "coffre_cle", [](Canvas& c) { Planks()(c); c.Dab(vec2(0.5f), vec2(0.24f), vec4(Rgb(0xD9A24A), 1.0f)); c.Dab(vec2(0.5f, 0.45f), vec2(0.08f), vec4(Rgb(0x3A2436), 1.0f)); c.Dab(vec2(0.5f, 0.58f), vec2(0.04f, 0.10f), vec4(Rgb(0x3A2436), 1.0f)); } },
				{ "tresor", [](Canvas& c) { Masonry(Rgb(0x7A5A2A), Rgb(0xE0B050))(c); c.Dab(vec2(0.5f), vec2(0.26f), vec4(Rgb(0x3A2436), 1.0f)); c.Dab(vec2(0.5f), vec2(0.17f), vec4(Rgb(0x7FE6D8), 1.0f)); } },
				{ "mousse_creux", Loose(Rgb(0x1F5560), Rgb(0x3E9C94), Rgb(0x9FF0D0), 14) },
				{ "mousse_creux_cote", [](Canvas& c) { Beds(Rgb(0x262A44), Rgb(0x4B5478), 5, 0.24f, 0.6f)(c); for (int i = 0; i < 26; ++i) { const float x = c.Dice().Unit(); c.Dab(vec2(x, 0.09f + 0.10f * c.Dice().Unit()), vec2(0.07f, 0.08f), vec4(glm::mix(Rgb(0x1F5560), Rgb(0x3E9C94), c.Dice().Unit()), 1.0f)); } } },
				{ "chapeau", Crop(Rgb(0x7D8FB0), Rgb(0xDCE6F4), 3, 0.62f, Rgb(0x58E0D8), 3, vec2(0.15f, 0.09f)) },
				{ "chapeau_pied", Bark(Rgb(0x8E93B8), Rgb(0xDDE3F2), 3, false) },
				{ "grand_chapeau", Loose(Rgb(0x2B7F9C), Rgb(0x4CC6CE), Rgb(0xE4FFF2), 12) },
				{ "cristal_creux", Loose(Rgb(0x5A5CC8), Rgb(0x86C8FA), Rgb(0xF2ECFF), 18) },
				{ "lampe_cristal", [](Canvas& c) { Masonry(Rgb(0x57506F), Rgb(0x9D95B6))(c); c.Dab(vec2(0.5f), vec2(0.40f), vec4(Rgb(0x86C8FA), 1.0f)); c.Dab(vec2(0.5f), vec2(0.27f), vec4(Rgb(0xF6F2FF), 1.0f)); } },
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
				{ "cendre", Loose(Rgb(0x3A3540), Rgb(0x5E5664), Rgb(0x8A7F8C), 6) },
				{ "basalte", Bark(Rgb(0x2B2A38), Rgb(0x56546A), 4, false) },
				{ "basalte_coupe", Rings(Rgb(0x2B2A38), Rgb(0x5C5A70)) },
				{ "etoile", Vein(Beds(Rgb(0x5C76B8), Rgb(0xA9C8F6), 4, 0.3f, 0.7f), Rgb(0xFFFFFF), Rgb(0xDDF0FF), 12) },
				{ "lampe_etoile", Panes(Rgb(0x9FC4F2), Rgb(0xF6FBFF)) },
				{ "brasier", Vein(Beds(Rgb(0x2B2430), Rgb(0x4A3A44), 4, 0.3f, 0.7f), Rgb(0xFFE08A), Rgb(0xE8502A), 7) },
				{ "glace", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x8FC4E6), Rgb(0xDDF3FF), c.Clouds(p, 3, 4) * 0.7f + c.Clouds(p, 9, 9, 1) * 0.3f), 1.0f); }); for (int i = 0; i < 20; ++i) { const float t = float(i) / 19.0f; c.Dab(vec2(0.1f + 0.5f * t, 0.2f + 0.6f * t), vec2(0.025f), vec4(Rgb(0xFFFFFF), 0.7f)); } } },
				{ "sel", Loose(Rgb(0xD8CFD6), Rgb(0xFBF6F2), Rgb(0xFFFFFF), 6) },
				{ "cristal_sel", Vein(Loose(Rgb(0xD9A9B8), Rgb(0xF6D9DE), Rgb(0xFFFFFF), 3), Rgb(0xFFFFFF), Rgb(0xF29FB4), 6) },
				{ "ombelle_pied", Bark(Rgb(0xB9A6C9), Rgb(0xEDE2F2), 5, false) },
				{ "ombelle_coupe", Rings(Rgb(0xB9A6C9), Rgb(0xF3EAF6)) },
				{ "ombelle", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x2F7F86), Rgb(0x58B7AE), c.Clouds(p, 4, 4)), 1.0f); }); for (int i = 0; i < 4; ++i) c.Dab(c.Anywhere(), vec2(0.07f + 0.05f * c.Dice().Unit()), vec4(Rgb(0xD9F6E0), 0.95f)); } },
				{ "ombelle_dessous", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x9E86B8), Rgb(0xE6D6F0), glm::fract(p.x * 8.0f)), 1.0f); }); } },
				{ "fleur_cendre", Crop(Rgb(0x4A3A44), Rgb(0x9A6A5A), 5, 0.75f, Rgb(0xFF8A3A), 4, vec2(0.09f, 0.09f)) },
				{ "fougere_givre", Blades(Rgb(0x7FA9C9), Rgb(0xF0FAFF), 9, 0.85f) },
				{ "bouton_spore", Crop(Rgb(0xB9A6C9), Rgb(0xEDE2F2), 3, 0.55f, Rgb(0x6FE0C8), 3, vec2(0.13f, 0.08f)) },
				{ "ecaille", Beds(vec3(0.62f), vec3(1.0f), 4, 0.10f, 0.5f) },
				{ "peau", Loose(vec3(0.72f), vec3(1.0f), vec3(0.62f), 5) },
				{ "dalle", Beds(vec3(0.42f), vec3(0.95f), 6, 0.22f, 0.9f) },
				{ "lueur", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(vec3(0.82f + 0.18f * c.Clouds(p, 5, 5)), 1.0f); }); } },
				{ "eau", [](Canvas& c) { c.Fill([&](vec2 p) { return vec4(glm::mix(Rgb(0x2E8E9E), Rgb(0x6FD0CB), c.Clouds(p, 4, 7) * 0.7f + c.Clouds(p, 9, 14, 1) * 0.3f), 0.72f); }); } },
			};
			return painters;
		}
	}

	TilePixels PaintTile(const std::string& name, std::uint32_t seed)
	{
		std::uint32_t mixed = seed;
		for (char letter : name) mixed = mixed * 31u + std::uint8_t(letter);
		Canvas canvas(mixed);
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
