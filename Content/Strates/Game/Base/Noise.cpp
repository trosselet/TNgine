#include "Noise.h"

#include <cmath>

namespace Strates
{
	namespace
	{
		float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
		float Mix(float a, float b, float t) { return a + (b - a) * t; }

		float Corner2(std::uint32_t h, float x, float y)
		{
			// Eight directions around the circle.
			static const float dirs[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { .7071f, .7071f }, { -.7071f, .7071f }, { .7071f, -.7071f }, { -.7071f, -.7071f } };
			const float* d = dirs[h & 7];
			return d[0] * x + d[1] * y;
		}

		float Corner3(std::uint32_t h, float x, float y, float z)
		{
			// The eight diagonals of a cube.
			return ((h & 1) ? x : -x) + ((h & 2) ? y : -y) + ((h & 4) ? z : -z);
		}
	}

	std::uint32_t HashCell(int x, int y, int z, std::uint32_t seed)
	{
		std::uint32_t h = seed * 0x9E3779B1u;
		h = (h ^ std::uint32_t(x)) * 0x85EBCA77u; h ^= h >> 15;
		h = (h ^ std::uint32_t(y)) * 0xC2B2AE3Du; h ^= h >> 13;
		h = (h ^ std::uint32_t(z)) * 0x27D4EB2Fu; h ^= h >> 16;
		return h;
	}

	std::uint32_t Random::Next()
	{
		m_State += 0x9E3779B97F4A7C15ull;
		std::uint64_t z = m_State;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return std::uint32_t((z ^ (z >> 31)) >> 32);
	}

	float Noise::At(float x, float y) const
	{
		const float fx = std::floor(x), fy = std::floor(y);
		const int ix = int(fx), iy = int(fy);
		const float dx = x - fx, dy = y - fy;
		const float u = Fade(dx), v = Fade(dy);
		const float a = Mix(Corner2(HashCell(ix, iy, 0, m_Seed), dx, dy), Corner2(HashCell(ix + 1, iy, 0, m_Seed), dx - 1, dy), u);
		const float b = Mix(Corner2(HashCell(ix, iy + 1, 0, m_Seed), dx, dy - 1), Corner2(HashCell(ix + 1, iy + 1, 0, m_Seed), dx - 1, dy - 1), u);
		return Mix(a, b, v) * 1.5f;
	}

	float Noise::At(float x, float y, float z) const
	{
		const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
		const int ix = int(fx), iy = int(fy), iz = int(fz);
		const float dx = x - fx, dy = y - fy, dz = z - fz;
		const float u = Fade(dx), v = Fade(dy), w = Fade(dz);
		float layers[2];
		for (int k = 0; k < 2; ++k)
		{
			const float oz = dz - float(k);
			const float a = Mix(Corner3(HashCell(ix, iy, iz + k, m_Seed), dx, dy, oz), Corner3(HashCell(ix + 1, iy, iz + k, m_Seed), dx - 1, dy, oz), u);
			const float b = Mix(Corner3(HashCell(ix, iy + 1, iz + k, m_Seed), dx, dy - 1, oz), Corner3(HashCell(ix + 1, iy + 1, iz + k, m_Seed), dx - 1, dy - 1, oz), u);
			layers[k] = Mix(a, b, v);
		}
		return Mix(layers[0], layers[1], w);
	}

	float Noise::Fractal(float x, float y, int octaves) const
	{
		float sum = 0.0f, strength = 1.0f, total = 0.0f;
		for (int i = 0; i < octaves; ++i)
		{
			sum += At(x, y) * strength;
			total += strength;
			x = x * 2.0f + 17.3f;
			y = y * 2.0f - 9.1f;
			strength *= 0.5f;
		}
		return sum / total;
	}
}
