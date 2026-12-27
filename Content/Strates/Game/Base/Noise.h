#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace Strates
{
	// Well mixed bits from a place and a seed: the same place always gives the same value, on any thread.
	std::uint32_t HashCell(int x, int y, int z, std::uint32_t seed);

	// A small, fast random generator (splitmix64).
	class Random
	{
	public:
		explicit Random(std::uint64_t seed) : m_State(seed) {}
		std::uint32_t Next();
		float Unit() { return float(Next() >> 8) * (1.0f / 16777216.0f); }             // [0, 1)
		int Range(int low, int high) { return low + int(Next() % std::uint32_t(high - low + 1)); }   // both included
		bool Chance(float probability) { return Unit() < probability; }

	private:
		std::uint64_t m_State;
	};

	// Gradient noise, about -1..1.
	class Noise
	{
	public:
		explicit Noise(std::uint32_t seed = 0) : m_Seed(seed) {}
		float At(float x, float y) const;
		float At(float x, float y, float z) const;
		// Several octaves, each twice as fine and half as strong.
		float Fractal(float x, float y, int octaves) const;

	private:
		std::uint32_t m_Seed;
	};
}
