#include "ShadowCascades.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

using namespace TNgine;

ShadowCascades TNgine::ComputeShadowCascades(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& lightDirection,
	const ShadowCascadeSettings& settings)
{
	ShadowCascades result;
	result.Count = std::clamp(settings.Count, 1u, kMaxShadowCascades);

	const glm::mat4 cameraWorld = glm::inverse(view);
	const glm::vec3 position(cameraWorld[3]);
	const glm::vec3 right = glm::normalize(glm::vec3(cameraWorld[0]));
	const glm::vec3 up = glm::normalize(glm::vec3(cameraWorld[1]));
	const glm::vec3 forward = -glm::normalize(glm::vec3(cameraWorld[2]));

	// Back from the perspective matrix (right-handed, depth [0, 1]):
	//   P[1][1] = 1 / tan(fovY / 2), P[0][0] = P[1][1] / aspect,
	//   P[2][2] = f / (n - f), P[3][2] = -f n / (f - n)  =>  n = P[3][2] / P[2][2], f = P[3][2] / (P[2][2] + 1).
	//
	// Orthographic (P[3][3] = 1, glm::ortho RH ZO): P[0][0] = 1 / half width, P[1][1] = 1 / half height,
	//   P[2][2] = -1 / (f - n), P[3][2] = -n / (f - n)  =>  n = P[3][2] / P[2][2], f = (P[3][2] - 1) / P[2][2].
	// The slices then keep the same width at every depth.
	const bool ortho = std::abs(projection[3][3] - 1.0f) < 1e-6f;
	const float tanX = 1.0f / projection[0][0];   // ortho: half width
	const float tanY = 1.0f / projection[1][1];   // ortho: half height
	float nearPlane = projection[3][2] / projection[2][2];
	float farPlane = 0.0f;
	if (ortho)
	{
		farPlane = (projection[3][2] - 1.0f) / projection[2][2];
		nearPlane = std::max(nearPlane, 0.05f);   // the view may start behind the eye: slices start just in front
	}
	else
	{
		farPlane = std::abs(projection[2][2] + 1.0f) > 1e-6f ? projection[3][2] / (projection[2][2] + 1.0f) : settings.Distance;
	}
	const float distance = std::max(std::min(farPlane, settings.Distance), nearPlane * 2.0f);
	const float lambda = ortho ? 0.0f : settings.SplitLambda;   // ortho: the texel density is the same everywhere

	const glm::vec3 direction = glm::normalize(lightDirection);
	const glm::vec3 lightUp = std::abs(direction.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
	const float resolution = static_cast<float>(std::max(settings.Resolution, 1u));

	float sliceNear = nearPlane;
	for (uint32 i = 0; i < result.Count; ++i)
	{
		// Practical split scheme: a blend of logarithmic (even texel density) and uniform slices.
		const float t = static_cast<float>(i + 1) / static_cast<float>(result.Count);
		const float logarithmic = nearPlane * std::pow(distance / nearPlane, t);
		const float uniform = nearPlane + (distance - nearPlane) * t;
		const float sliceFar = i + 1 == result.Count ? distance : lambda * logarithmic + (1.0f - lambda) * uniform;

		// Bounding sphere of the slice: its size does not change when the camera turns, so the
		// texel size stays constant (no shimmering from resizing).
		glm::vec3 corners[8];
		glm::vec3 center(0.0f);
		for (int c = 0; c < 8; ++c)
		{
			const float z = (c & 4) ? sliceFar : sliceNear;
			const float spread = ortho ? 1.0f : z;   // perspective: wider with depth
			corners[c] = position + forward * z + right * (((c & 1) ? tanX : -tanX) * spread) + up * (((c & 2) ? tanY : -tanY) * spread);
			center += corners[c];
		}
		center /= 8.0f;
		float radius = 0.0f;
		for (const glm::vec3& corner : corners)
		{
			radius = std::max(radius, glm::length(corner - center));
		}
		radius = std::ceil(radius * 16.0f) / 16.0f;

		const float back = radius + settings.CasterMargin;
		const glm::mat4 lightView = glm::lookAt(center - direction * back, center, lightUp);
		glm::mat4 lightProjection = glm::ortho(-radius, radius, -radius, radius, 0.0f, back + radius);

		// Snap to whole texels: the world origin lands on a texel corner in every frame.
		const glm::vec4 origin = lightProjection * lightView * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		const glm::vec2 texels = glm::vec2(origin) * (resolution * 0.5f);
		const glm::vec2 offset = (glm::round(texels) - texels) * (2.0f / resolution);
		lightProjection[3][0] += offset.x;
		lightProjection[3][1] += offset.y;

		result.ViewProjection[i] = lightProjection * lightView;
		result.SplitFar[i] = sliceFar;
		result.TexelSize[i] = 2.0f * radius / resolution;
		sliceNear = sliceFar;
	}
	return result;
}
