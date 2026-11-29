#ifndef THUMBNAIL_CACHE_H__INCLUDED
#define THUMBNAIL_CACHE_H__INCLUDED

#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <Render/Assets/AssetManager.h>
#include <Scene/Prefab.h>
#include <Scene/SceneRenderer.h>

namespace TNgine
{
	// Preview images for the content browser:
	//   textures: the texture itself
	//   models, prefabs, scenes: rendered once into a small texture, framed on their meshes
	// Rendering happens in Render(), one preview per frame (a dedicated SceneRenderer, so the
	// main view's buffers are not resized back and forth).
	class ThumbnailCache
	{
	public:
		static constexpr uint32 kSize = 192;   // pixels

		ThumbnailCache(RHIDevice& device, ShaderLibrary& shaders, AssetManager& assets, PrefabLibrary& prefabs, const SceneSerializerContext& context);

		// Bindless texture index of the preview, 0 while it is not ready (it is queued) or impossible.
		uint32 Get(const std::string& path);
		// Renders the next queued preview (call once per frame, outside other rendering).
		void Render(RHICommandList& cmd);
		// The file changed (saved prefab, scene): render it again next time.
		void Invalidate(const std::string& path);

	private:
		bool BuildPreviewScene(const std::string& path, Scene& scene);

	private:
		RHIDevice& m_Device;
		AssetManager& m_Assets;
		PrefabLibrary& m_Prefabs;
		SceneSerializerContext m_Context;
		std::unique_ptr<SceneRenderer> m_Renderer;
		std::unordered_map<std::string, Ref<RHITexture>> m_Thumbnails;
		std::deque<std::string> m_Queue;
		std::unordered_set<std::string> m_Queued;
		std::unordered_set<std::string> m_Failed;
	};
}

#endif // !THUMBNAIL_CACHE_H__INCLUDED
