#ifndef SCENE_SKY_LIGHTING_H__INCLUDED
#define SCENE_SKY_LIGHTING_H__INCLUDED

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>
#include <Render/Texture/Image.h>

#include "SceneEnvironment.h"

namespace TNgine
{
	// Image-based lighting: what the sky sends to every surface, blurred beforehand by how rough the
	// surface is, so the shader (lighting.glsl) only looks it up.
	//
	// The procedural sky is the same all around the vertical axis: a small table (elevation x
	// roughness) holds all of it, made again in about a millisecond when a colour changes.
	// An environment image needs a real map: its mip levels are its blurred versions.
	namespace SkyLighting
	{
		// Mirror of lighting.glsl.
		constexpr uint32 kElevations = 64;          // -1..1, denser around the horizon
		constexpr uint32 kRoughnessLevels = 8;      // 0..1
		constexpr uint32 kTableSize = kElevations * (kRoughnessLevels + 1);   // + a row of diffuse light
		constexpr uint32 kHarmonics = 9;            // an image's diffuse light (second order)

		// Linear colour of the procedural sky at an elevation (the direction's y), as sky.frag without
		// the sun. Fog included.
		glm::vec3 SkyColor(const SceneEnvironment& environment, float y);

		using Table = std::array<glm::vec4, kTableSize>;
		Table MakeTable(const SceneEnvironment& environment);

		// Diffuse light is scaled so that a white surface facing the default sky gets this
		// luminance (times the light's Ambient).
		constexpr float kAmbientReference = 0.64f;
		float AmbientScale();

		// A panorama (equirectangular, 2:1) ready to light a scene. Pure CPU part, testable.
		struct Panorama
		{
			FloatImage Background;                   // at most 4096 wide
			std::vector<FloatImage> Reflections;     // mip levels: sharp to fully rough
			std::array<glm::vec4, kHarmonics> Harmonics{};   // diffuse light, AmbientScale applied
		};
		Panorama MakePanorama(FloatImage image);

		// Texture coordinates of a direction: the middle of the image is -Z, its top +Y.
		glm::vec2 PanoramaUV(const glm::vec3& direction);
		glm::vec3 EvaluateHarmonics(const std::array<glm::vec4, kHarmonics>& harmonics, const glm::vec3& normal);

		struct EnvironmentMap
		{
			Ref<RHITexture> Background;
			Ref<RHITexture> Reflections;
			std::array<glm::vec4, kHarmonics> Harmonics{};
			bool IsValid() const { return Background && Reflections; }
		};
		EnvironmentMap LoadEnvironmentMap(RHIDevice& device, const std::string& path);
		EnvironmentMap MakeEnvironmentMap(RHIDevice& device, FloatImage image, const std::string& name);
	}

	// Colour grading tables: a .cube file (Adobe / Resolve) or an image of N slices side by side
	// (N*N x N pixels, blue from left to right), in display (sRGB) values.
	namespace ColorLut
	{
		bool ParseCube(const std::string& text, FloatImage& strip, std::string* error = nullptr);   // -> N*N x N
		Ref<RHITexture> Load(RHIDevice& device, const std::string& path);
		bool IsLutFile(std::string_view path);   // .cube
	}
}

#endif // !SCENE_SKY_LIGHTING_H__INCLUDED
