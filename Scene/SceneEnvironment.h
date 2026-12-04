#ifndef SCENE_ENVIRONMENT_H__INCLUDED
#define SCENE_ENVIRONMENT_H__INCLUDED

#include <Core/PrimitivesTypes.h>

#include <glm/glm.hpp>

namespace TNgine
{
	// How the HDR image of the scene becomes the picture on screen.
	enum class ToneMapping : uint32
	{
		None = 0,      // clamp: values above 1 burn out
		Neutral = 1,   // Khronos PBR Neutral: colours untouched up to ~0.8, highlights rolled off
		ACES = 2,      // filmic (Narkowicz fit): more contrast, saturated colours shift
	};

	// Scene-wide rendering settings, saved with the scene.
	struct SceneEnvironment
	{
		float Exposure = 1.0f;                         // linear multiplier before tone mapping
		ToneMapping Tonemapper = ToneMapping::Neutral;

		bool Bloom = true;                             // glow around bright pixels (emissive, highlights)
		float BloomIntensity = 0.04f;                  // how much of the blurred image is added
		float BloomThreshold = 1.0f;                   // HDR brightness where bloom starts (soft knee)

		// Screen-space ambient occlusion: creases, corners and the ground under objects get darker.
		bool AmbientOcclusion = true;
		float OcclusionRadius = 0.6f;                  // metres: how far around a point hides its sky
		float OcclusionIntensity = 1.0f;

		// Procedural sky behind everything (off: the clear colour). Colours are sRGB.
		bool Sky = true;
		glm::vec3 SkyTop = { 0.30f, 0.50f, 0.85f };
		glm::vec3 SkyHorizon = { 0.74f, 0.83f, 0.94f };
		glm::vec3 SkyGround = { 0.36f, 0.35f, 0.33f };
		float SkyIntensity = 1.0f;
		bool Sun = true;                               // a disc where the directional light comes from
		float SunSize = 1.2f;                          // degrees (the real sun: about 0.5)
		float SunIntensity = 25.0f;                    // HDR: it glows through the bloom

		// Distance fog: far things fade into its colour (exponential, from FogStart on).
		bool Fog = false;
		glm::vec3 FogColor = { 0.74f, 0.83f, 0.94f };   // sRGB; the sky's horizon looks right
		float FogDensity = 0.02f;
		float FogStart = 10.0f;

		// Colour grading, after the lighting (the defaults change nothing).
		float Temperature = 0.0f;                      // -1 cold (blue) .. 1 warm (orange)
		float Tint = 0.0f;                             // -1 green .. 1 magenta
		float Contrast = 1.0f;                         // around middle grey
		float Saturation = 1.0f;                       // 0 black and white
		float Vignette = 0.0f;                         // darker corners, 0..1

		// The room that Audio Sources' reverb sends echo in.
		float ReverbRoom = 0.6f;                       // 0 a small room .. 1 a cave
		float ReverbDamping = 0.4f;                    // 0 hard, bright walls .. 1 soft, dull ones
	};

	const char* ToString(ToneMapping mode);
	ToneMapping ToneMappingFromString(const char* name, ToneMapping fallback = ToneMapping::Neutral);
}

#endif // !SCENE_ENVIRONMENT_H__INCLUDED
