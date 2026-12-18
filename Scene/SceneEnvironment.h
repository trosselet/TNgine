#ifndef SCENE_ENVIRONMENT_H__INCLUDED
#define SCENE_ENVIRONMENT_H__INCLUDED

#include <Core/PrimitivesTypes.h>

#include <string>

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
	// How jagged edges are smoothed.
	//   Temporal: from several frames, each seen a fraction of a pixel aside (thin things, textures and
	//             highlights stop shimmering too); FXAA: from the edges of the final picture, sharper
	//             in movement but less smooth.
	enum class AntiAliasing : uint32 { None, FXAA, Temporal };

	struct SceneEnvironment
	{
		AntiAliasing Smoothing = AntiAliasing::Temporal;
		float Exposure = 1.0f;                         // linear multiplier before tone mapping
		// Exposure that follows the picture's brightness, as an eye does (Exposure then corrects it).
		bool AutoExposure = false;
		float AutoExposureMin = 0.4f;                  // how far it may darken
		float AutoExposureMax = 4.0f;                  // and brighten
		float AutoExposureSpeed = 1.5f;                // higher: quicker to adapt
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
		// A panorama in place of the gradient (equirectangular, 2:1; .hdr best). It lights the scene too.
		std::string SkyImage;
		float SkyRotation = 0.0f;                      // degrees around Y, of the image
		// Reflections of the sky on every surface, by how rough it is. They fade with the light's
		// Ambient under 0.2 (night, indoor scenes).
		float ReflectionIntensity = 1.0f;
		// And of the scene itself on smooth ones, as far as the picture shows it (screen space).
		bool SceneReflections = true;
		float SceneReflectionDistance = 25.0f;         // metres: what is further is not reflected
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
		std::string Lut;                               // colour table: a .cube file, or an image of N slices (N*N x N)
		float LutStrength = 1.0f;                      // 0 off .. 1 full

		// The room that Audio Sources' reverb sends echo in.
		float ReverbRoom = 0.6f;                       // 0 a small room .. 1 a cave
		float ReverbDamping = 0.4f;                    // 0 hard, bright walls .. 1 soft, dull ones
		// The echo the Audio Sources' Echo sends repeat in.
		float EchoDelay = 0.35f;                       // seconds between repeats
		float EchoFeedback = 0.35f;                    // how much of it each repeat keeps, 0..0.95
		// The whole sound of the scene: lows, mids and highs, in decibels (0: as they are).
		float EqualizerLow = 0.0f, EqualizerMid = 0.0f, EqualizerHigh = 0.0f;
	};

	const char* ToString(AntiAliasing mode);
	AntiAliasing AntiAliasingFromString(const char* name, AntiAliasing fallback = AntiAliasing::Temporal);
	const char* ToString(ToneMapping mode);
	ToneMapping ToneMappingFromString(const char* name, ToneMapping fallback = ToneMapping::Neutral);
}

#endif // !SCENE_ENVIRONMENT_H__INCLUDED
