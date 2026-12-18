#ifndef SCENE_REFLECTION_PROBES_H__INCLUDED
#define SCENE_REFLECTION_PROBES_H__INCLUDED

#include <string>

#include <glm/glm.hpp>

#include <Render/Texture/Image.h>

namespace TNgine
{
	// Reflection probes (ReflectionProbeComponent): what is around a point, captured once (baked) in
	// six directions, put together as a panorama and blurred by roughness like a sky image. Surfaces in
	// its box reflect it (corrected for where they stand in the box) instead of the sky: a room, a cave,
	// a street get their own reflections. The CPU part, testable.
	namespace ReflectionProbes
	{
		// The six directions a probe looks in (+X -X +Y -Y +Z -Z): forward and up of each.
		void FaceAxes(int face, glm::vec3& forward, glm::vec3& up);
		// The six square captures (row 0 at the top, as rendered) as one panorama (2:1, -Z in the
		// middle, +Y at the top: SkyLighting::PanoramaUV).
		FloatImage Panorama(const FloatImage (&faces)[6], uint32 width);
		// Radiance (.hdr), as image tools and stb_image read it. Virtual paths ("Textures://...") are written
		// where the content is.
		bool WriteHdr(const std::string& path, const FloatImage& image);
		// Where a scene's probe is kept: Textures://Probes/<scene>_<id>.hdr.
		std::string BakedPath(const std::string& scenePath, uint64 probe);
	}
}

#endif // !SCENE_REFLECTION_PROBES_H__INCLUDED
