#include "ThumbnailCache.h"

#include <Scene/MaterialAsset.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>

#include <Render/Assets/AssetFile.h>
#include <Scene/ModelInstance.h>

using namespace TNgine;

namespace
{
	enum class PreviewKind { None, Texture, Model, Prefab, Scene, Material };

	PreviewKind KindOf(const std::string& path)
	{
		const std::string extension = AssetExtension(path);
		if (AssetManager::IsImageFile(path)) return PreviewKind::Texture;
		if (AssetManager::IsModelFile(path)) return PreviewKind::Model;
		if (extension == ".tprefab") return PreviewKind::Prefab;
		if (extension == ".tscene") return PreviewKind::Scene;
		if (extension == ".tmat") return PreviewKind::Material;
		return PreviewKind::None;
	}

	// World bounds of what the preview should show. Very large flat meshes (grounds, floors)
	// are left out when there is anything else, or a scene preview is all ground.
	bool FrameBounds(Scene& scene, glm::vec3& outMin, glm::vec3& outMax)
	{
		struct Box { glm::vec3 Min, Max; };
		std::vector<Box> boxes;
		for (auto [handle, transform, renderer] : scene.View<TransformComponent, MeshRendererComponent>().each())
		{
			if (!renderer.MeshAsset) continue;
			const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
			const glm::vec3 lo = renderer.MeshAsset->GetBoundsMin(), hi = renderer.MeshAsset->GetBoundsMax();
			Box box{ glm::vec3(std::numeric_limits<float>::max()), glm::vec3(std::numeric_limits<float>::lowest()) };
			for (int c = 0; c < 8; ++c)
			{
				const glm::vec3 corner((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z);
				const glm::vec3 p = glm::vec3(world * glm::vec4(corner, 1.0f));
				box.Min = glm::min(box.Min, p);
				box.Max = glm::max(box.Max, p);
			}
			boxes.push_back(box);
		}
		if (boxes.empty()) return false;

		auto isGround = [](const Box& b)
		{
			const glm::vec3 size = b.Max - b.Min;
			return std::max(size.x, size.z) > 12.0f && size.y < 0.5f;
		};
		const bool onlyGround = std::all_of(boxes.begin(), boxes.end(), isGround);

		outMin = glm::vec3(std::numeric_limits<float>::max());
		outMax = glm::vec3(std::numeric_limits<float>::lowest());
		for (const Box& b : boxes)
		{
			if (!onlyGround && isGround(b)) continue;
			outMin = glm::min(outMin, b.Min);
			outMax = glm::max(outMax, b.Max);
		}
		return true;
	}
}

ThumbnailCache::ThumbnailCache(RHIDevice& device, ShaderLibrary& shaders, AssetManager& assets, PrefabLibrary& prefabs, const SceneSerializerContext& context)
	: m_Device(device), m_Assets(assets), m_Prefabs(prefabs), m_Context(context)
{
	m_Renderer = std::make_unique<SceneRenderer>(device, shaders);
}

uint32 ThumbnailCache::Get(const std::string& path)
{
	const PreviewKind kind = KindOf(path);
	if (kind == PreviewKind::None || m_Failed.count(path))
	{
		return 0;
	}
	if (kind == PreviewKind::Texture)
	{
		// The texture is its own preview (loaded once, shared with the scene).
		if (Ref<RHITexture> texture = m_Assets.LoadTexture(path)) return texture->GetBindlessIndex();
		m_Failed.insert(path);
		return 0;
	}

	if (auto it = m_Thumbnails.find(path); it != m_Thumbnails.end() && it->second)
	{
		return it->second->GetBindlessIndex();
	}
	if (m_Queued.insert(path).second)
	{
		m_Queue.push_back(path);
	}
	return 0;
}

void ThumbnailCache::Invalidate(const std::string& path)
{
	m_Thumbnails.erase(path);
	m_Failed.erase(path);
}

bool ThumbnailCache::BuildPreviewScene(const std::string& path, Scene& scene)
{
	switch (KindOf(path))
	{
	case PreviewKind::Model:
		if (Ref<Model> model = m_Assets.LoadModel(path))
		{
			InstantiateModel(scene, *model);
			return true;
		}
		return false;
	case PreviewKind::Prefab:
		return static_cast<bool>(m_Prefabs.Instantiate(scene, path));
	case PreviewKind::Scene:
	{
		std::vector<byte> bytes;
		if (!ReadAssetFile(path, bytes)) return false;
		try
		{
			return SceneSerializer::Load(scene, SceneSerializer::Json::parse(bytes.begin(), bytes.end()), m_Context);
		}
		catch (const std::exception&)
		{
			return false;
		}
	}
	case PreviewKind::Material:
	{
		MaterialParams material;
		if (!MaterialAsset::LoadFile(path, material, m_Context) || !m_Context.Meshes) return false;
		Entity ball = scene.CreateEntity("Preview");
		auto& renderer = ball.AddComponent<MeshRendererComponent>();
		static_cast<MaterialParams&>(renderer) = material;
		renderer.MeshAsset = m_Context.Meshes->Get("sphere");
		return static_cast<bool>(renderer.MeshAsset);
	}
	default:
		return false;
	}
}

void ThumbnailCache::Render(RHICommandList& cmd)
{
	if (m_Queue.empty())
	{
		return;
	}
	const std::string path = m_Queue.front();
	m_Queue.pop_front();
	m_Queued.erase(path);

	Scene scene;
	glm::vec3 lo, hi;
	if (!BuildPreviewScene(path, scene) || !FrameBounds(scene, lo, hi))
	{
		m_Failed.insert(path);
		return;
	}

	// A light of its own when the asset has none (models, most prefabs).
	if (scene.View<DirectionalLightComponent>().empty())
	{
		Entity sun = scene.CreateEntity("Preview Sun");
		sun.GetTransform().Rotation = { glm::radians(-45.0f), glm::radians(35.0f), 0.0f };
		auto& light = sun.AddComponent<DirectionalLightComponent>();
		light.Intensity = 1.6f;
		light.Ambient = 0.45f;
	}
	scene.GetEnvironment().Bloom = false;

	TextureDesc desc;
	desc.Width = kSize;
	desc.Height = kSize;
	desc.Format = m_Device.GetSwapchainFormat();
	desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
	desc.DebugName = "Thumbnail " + path;
	Ref<RHITexture> target = m_Device.CreateTexture(desc);
	if (!target)
	{
		m_Failed.insert(path);
		return;
	}

	// Three-quarter view from above, the bounding sphere filling the frame.
	const glm::vec3 center = (lo + hi) * 0.5f;
	const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.05f);
	const float fov = glm::radians(35.0f);
	const glm::vec3 direction = glm::normalize(glm::vec3(1.0f, 0.75f, 1.25f));
	const float distance = radius / std::sin(fov * 0.5f) * 1.05f;

	SceneRenderSettings settings;
	settings.ClearColor = { 0.10f, 0.115f, 0.14f, 1.0f };
	settings.OverrideCamera = true;
	settings.CameraPosition = center + direction * distance;
	settings.View = glm::lookAt(settings.CameraPosition, center, glm::vec3(0.0f, 1.0f, 0.0f));
	settings.Projection = glm::perspective(fov, 1.0f, std::max(distance - radius * 2.0f, 0.01f), distance + radius * 2.0f);
	settings.ShadowResolution = 512;
	settings.SingleFrame = true;

	m_Renderer->Render(scene, cmd, target.get(), { kSize, kSize }, settings);
	m_Thumbnails[path] = target;
}
