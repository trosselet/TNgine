#ifndef SHADOW_CASCADES_H__INCLUDED
#define SHADOW_CASCADES_H__INCLUDED

#include <array>

#include <glm/glm.hpp>

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	// Cascaded shadow maps for a directional light: the camera frustum, up to a shadow distance,
	// is cut into slices along the view direction; each slice gets its own orthographic shadow
	// map, small slices near the camera (sharp) and large ones far away.
	inline constexpr uint32 kMaxShadowCascades = 4;

	struct ShadowCascadeSettings
	{
		uint32 Count = 4;              // 1..kMaxShadowCascades
		float Distance = 40.0f;        // shadows end this far from the camera (view depth)
		float SplitLambda = 0.75f;     // 0: uniform slices, 1: logarithmic
		uint32 Resolution = 2048;      // texels per cascade side
		float CasterMargin = 50.0f;    // casters this far behind a slice (towards the light) still cast
	};

	struct ShadowCascades
	{
		uint32 Count = 0;
		// World -> light clip space (x, y in [-1, 1], depth in [0, 1]) per cascade.
		std::array<glm::mat4, kMaxShadowCascades> ViewProjection{};
		// View depth (along the camera forward axis) where each cascade ends.
		std::array<float, kMaxShadowCascades> SplitFar{};
		// Size of one shadow texel in world units, per cascade (for the normal-offset bias).
		std::array<float, kMaxShadowCascades> TexelSize{};
	};

	// view / projection: the camera (right-handed perspective, depth [0, 1], as glm::perspective
	// with GLM_FORCE_DEPTH_ZERO_TO_ONE). lightDirection: the direction the light travels.
	// Each cascade is fitted to a bounding sphere of its slice and snapped to whole texels, so the
	// shadows do not shimmer when the camera moves or turns.
	ShadowCascades ComputeShadowCascades(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& lightDirection,
		const ShadowCascadeSettings& settings);
}

#endif // !SHADOW_CASCADES_H__INCLUDED
