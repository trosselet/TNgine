#ifndef MATERIAL_ASSET_H__INCLUDED
#define MATERIAL_ASSET_H__INCLUDED

#include <string>

#include "SceneSerializer.h"

namespace TNgine
{
	// A material saved on its own (.tmat), shared by every mesh renderer that names it
	// (MeshRendererComponent::Material), like Unity's materials:
	//
	//   { "format": "TNgine.Material", "version": 1, "color": [...], "metallic": 0.2, ...,
	//     "texture": "Textures://wood.png", "normalMap": "Textures://wood_n.png#linear" }
	//
	// Textures are saved by name through the context's texture library, like scenes.
	namespace MaterialAsset
	{
		inline constexpr const char* kExtension = ".tmat";

		SceneSerializer::Json Save(const MaterialParams& material, const SceneSerializerContext& context);
		bool Load(const SceneSerializer::Json& data, MaterialParams& out, const SceneSerializerContext& context, std::string* error = nullptr);

		// path: "Materials://Wood.tmat" (VFS) or a disk path.
		bool SaveToFile(const MaterialParams& material, const std::string& path, const SceneSerializerContext& context, std::string* error = nullptr);
		bool LoadFile(const std::string& path, MaterialParams& out, const SceneSerializerContext& context, std::string* error = nullptr);

		bool SameParams(const MaterialParams& a, const MaterialParams& b);
	}
}

#endif // !MATERIAL_ASSET_H__INCLUDED
