#ifndef MATERIAL_H__INCLUDED
#define MATERIAL_H__INCLUDED

#include <array>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include <RHI/RHI.h>

namespace TNgine
{
	// How a surface's alpha (colour alpha x texture alpha) is used, like glTF's alphaMode.
	enum class AlphaMode : uint8_t
	{
		Opaque = 0,   // alpha ignored
		Mask = 1,     // cut out below AlphaCutoff (leaves, fences, cards); casts cut-out shadows
		Blend = 2,    // see-through (glass, water, ghosts): drawn after the solid things, far to near; no shadows
	};

	// Metallic-roughness PBR surface (the glTF 2.0 model). Every texture is optional: a missing
	// map leaves its factor alone. Colours are sRGB like everywhere in the editor; data maps
	// (normal, metallic-roughness, occlusion) must be linear textures (AssetManager::LinearName).
	struct MaterialParams
	{
		glm::vec4 Color = { 1.0f, 1.0f, 1.0f, 1.0f };   // base colour (sRGB) and alpha
		Ref<RHITexture> Texture;                         // base colour map (sRGB)

		float Metallic = 0.0f;                           // 0 = dielectric, 1 = metal
		float Roughness = 0.6f;                          // 0 = mirror, 1 = fully rough
		Ref<RHITexture> MetallicRoughnessMap;            // G: roughness, B: metallic (linear)

		Ref<RHITexture> NormalMap;                       // tangent space, +Y up (linear)
		float NormalScale = 1.0f;

		Ref<RHITexture> OcclusionMap;                    // R: ambient occlusion (linear)
		float OcclusionStrength = 1.0f;

		glm::vec3 Emissive = { 0.0f, 0.0f, 0.0f };      // sRGB
		float EmissiveStrength = 1.0f;
		Ref<RHITexture> EmissiveMap;                     // sRGB

		AlphaMode Alpha = AlphaMode::Opaque;
		float AlphaCutoff = 0.5f;                        // Mask
		bool DoubleSided = false;                        // both faces drawn (leaves, cloth, thin glass)
	};

	inline const char* ToString(AlphaMode mode)
	{
		return mode == AlphaMode::Mask ? "mask" : mode == AlphaMode::Blend ? "blend" : "opaque";
	}
	inline AlphaMode AlphaModeFromString(const std::string& name)   // "mask", "blend" (glTF's "MASK" too); else opaque
	{
		if (name == "mask" || name == "MASK") return AlphaMode::Mask;
		if (name == "blend" || name == "BLEND") return AlphaMode::Blend;
		return AlphaMode::Opaque;
	}

	// The texture slots of a material, for code that treats them alike (serialization, editors).
	struct MaterialTextureSlot
	{
		const char* Key;                                 // scene file key
		const char* Label;                               // editor label
		Ref<RHITexture> MaterialParams::* Member;
		bool SRGB;                                       // colour data; false = linear data map
	};

	inline constexpr std::array<MaterialTextureSlot, 5> kMaterialTextureSlots = { {
		{ "texture", "Base colour", &MaterialParams::Texture, true },
		{ "normalMap", "Normal", &MaterialParams::NormalMap, false },
		{ "metallicRoughnessMap", "Metal / rough", &MaterialParams::MetallicRoughnessMap, false },
		{ "occlusionMap", "Occlusion", &MaterialParams::OcclusionMap, false },
		{ "emissiveMap", "Emissive", &MaterialParams::EmissiveMap, true },
	} };
}

#endif // !MATERIAL_H__INCLUDED
