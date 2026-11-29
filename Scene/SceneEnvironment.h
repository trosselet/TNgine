#ifndef SCENE_ENVIRONMENT_H__INCLUDED
#define SCENE_ENVIRONMENT_H__INCLUDED

#include <Core/PrimitivesTypes.h>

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
	};

	const char* ToString(ToneMapping mode);
	ToneMapping ToneMappingFromString(const char* name, ToneMapping fallback = ToneMapping::Neutral);
}

#endif // !SCENE_ENVIRONMENT_H__INCLUDED
