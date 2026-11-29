#ifndef ASSET_MANAGER_H__INCLUDED
#define ASSET_MANAGER_H__INCLUDED

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include <Render/Mesh/MeshLibrary.h>
#include <Render/Model/Model.h>
#include <Render/Texture/TextureLibrary.h>

namespace TNgine
{
	// Owns the mesh and texture libraries and loads files into them on demand:
	//
	//   assets.LoadTexture("Textures://bricks.png");              // name = path
	//   Ref<Model> table = assets.LoadModel("Models://Table/table.gltf");
	//   // meshes:   "Models://Table/table.gltf#<mesh>.<primitive>"
	//   // textures: the image path when it is a separate file, else "<model>#image<i>"
	//   assets.LoadTexture(AssetManager::LinearName("Textures://bricks_n.png"));   // data map
	//
	// Textures are sRGB colour by default; data maps (normal, roughness...) are loaded linear
	// under the name "<path>?linear", so both kinds of the same file can coexist.
	//
	// Asking a library for a name that is not loaded yet loads it (a scene that uses a model
	// loads the model). Without a device (tools, tests) meshes are CPU-only and there are no textures.
	class AssetManager
	{
	public:
		explicit AssetManager(RHIDevice* device);
		AssetManager(const AssetManager&) = delete;
		AssetManager& operator=(const AssetManager&) = delete;

		MeshLibrary& GetMeshes() { return m_Meshes; }
		const MeshLibrary& GetMeshes() const { return m_Meshes; }
		TextureLibrary& GetTextures() { return m_Textures; }
		const TextureLibrary& GetTextures() const { return m_Textures; }

		// Cached by path; nullptr (logged) when the file cannot be loaded.
		Ref<RHITexture> LoadTexture(const std::string& path) { return m_Textures.Get(path); }
		Ref<Model> LoadModel(const std::string& path);
		std::vector<std::string> GetLoadedModels() const;

		static bool IsModelFile(std::string_view path);
		static bool IsImageFile(std::string_view path);
		static std::string MeshName(const std::string& modelPath, size_t mesh, size_t primitive);
		static std::string ImageName(const std::string& modelPath, size_t image);
		static std::string LinearName(const std::string& textureName);   // "<name>?linear"
		static bool IsLinearName(std::string_view textureName);
		static std::string_view StripLinear(std::string_view textureName);

	private:
		RHIDevice* m_Device = nullptr;
		MeshLibrary m_Meshes;
		TextureLibrary m_Textures;
		std::unordered_map<std::string, Ref<Model>> m_Models;
		std::unordered_set<std::string> m_Failed;   // files that failed: not retried every frame
	};
}

#endif // !ASSET_MANAGER_H__INCLUDED
