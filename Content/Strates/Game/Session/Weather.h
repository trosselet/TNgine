#pragma once

#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Generation/WorldGenerator.h>
#include <Game/Render/IVoxelRenderer.h>

namespace Strates
{
	class World;

	// What falls from the sky: rain, coral dust, rime or glowing spores, each country its own. When, only
	// depends on the seed and the date, so nothing of it is saved.
	class Weather
	{
	public:
		Weather(TileSet& tiles, std::uint32_t seed);

		// `date` in days. `forced`: always at its strongest (measurements).
		void Update(float date, Fall country, bool forced, float dt);

		float Strength() const { return m_Strength; }   // 0 clear .. 1
		Fall Kind() const { return m_Kind; }
		const char* Name() const;                        // "Clear" when nothing falls
		float WarmthRate() const;                        // to who stands under it, a second
		float GrowthRate() const { return m_Kind == Fall::Rain ? 1.0f + m_Strength : 1.0f; }

		// What it does to the light, and what falls around the eye.
		void Apply(const World& world, FrameView& view) const;

	private:
		Noise m_Noise;
		std::uint16_t m_Tile;
		Fall m_Kind = Fall::Rain;
		float m_Strength = 0.0f;
	};
}
