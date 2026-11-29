#include "AssetManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include <Core/Utils/Utils.hpp>
#include <Render/Model/GltfImporter.h>
#include <Render/Texture/Image.h>

using namespace TNgine;

namespace
{
	std::string Lower(std::string_view text)
	{
		std::string result(text);
		std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		return result;
	}

	bool EndsWith(const std::string& text, std::string_view suffix)
	{
		return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
	}

	float LinearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

	// "Models://a.gltf#0.1" -> "Models://a.gltf" (empty when the name is not a model part).
	std::string ModelOf(std::string_view name)
	{
		const size_t hash = name.rfind('#');
		if (hash == std::string_view::npos) return {};
		std::string model(name.substr(0, hash));
		return AssetManager::IsModelFile(model) ? model : std::string();
	}
}

AssetManager::AssetManager(RHIDevice* device) : m_Device(device)
{
	m_Meshes.SetLoader([this](std::string_view name) -> Ref<Mesh>
	{
		const std::string model = ModelOf(name);
		if (!model.empty()) LoadModel(model);   // registers its meshes
		return nullptr;
	});

	m_Textures.SetLoader([this](std::string_view name) -> Ref<RHITexture>
	{
		const std::string model = ModelOf(name);
		if (!model.empty())
		{
			LoadModel(model);
			return nullptr;
		}
		const std::string path(name);
		if (!m_Device || !IsImageFile(path) || m_Failed.count(path)) return nullptr;

		Ref<RHITexture> texture = ImageLoader::LoadTexture(*m_Device, path);
		if (!texture) m_Failed.insert(path);
		return texture;
	});
}

bool AssetManager::IsModelFile(std::string_view path)
{
	const std::string lower = Lower(path);
	return EndsWith(lower, ".gltf") || EndsWith(lower, ".glb");
}

bool AssetManager::IsImageFile(std::string_view path)
{
	const std::string lower = Lower(path);
	for (std::string_view extension : { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".gif", ".hdr" })
	{
		if (EndsWith(lower, extension)) return true;
	}
	return false;
}

std::string AssetManager::MeshName(const std::string& modelPath, size_t mesh, size_t primitive)
{
	return modelPath + "#" + std::to_string(mesh) + "." + std::to_string(primitive);
}

std::string AssetManager::ImageName(const std::string& modelPath, size_t image)
{
	return modelPath + "#image" + std::to_string(image);
}

std::vector<std::string> AssetManager::GetLoadedModels() const
{
	std::vector<std::string> names;
	for (const auto& [path, model] : m_Models) names.push_back(path);
	std::sort(names.begin(), names.end());
	return names;
}

Ref<Model> AssetManager::LoadModel(const std::string& path)
{
	if (auto it = m_Models.find(path); it != m_Models.end()) return it->second;
	if (m_Failed.count(path)) return nullptr;

	ModelData data;
	std::string error, warnings;
	if (!GltfImporter::Import(path, data, &error, &warnings))
	{
		CLOG_ERROR("[Assets] {}", error);
		m_Failed.insert(path);
		return nullptr;
	}
	if (!warnings.empty()) CLOG_WARN("[Assets] '{}': {}", path, warnings);

	auto model = std::make_shared<Model>();
	model->Path = path;
	model->Nodes = data.Nodes;

	// Textures: a separate image file is shared by name with everything else that uses it.
	std::vector<Ref<RHITexture>> textures(data.Images.size());
	for (size_t i = 0; i < data.Images.size(); ++i)
	{
		const ModelImage& image = data.Images[i];
		const std::string name = image.SourcePath.empty() ? ImageName(path, i) : image.SourcePath;
		if (m_Textures.Contains(name))
		{
			textures[i] = m_Textures.Get(name);
		}
		else if (m_Device && image.Pixels.IsValid())
		{
			textures[i] = ImageLoader::CreateTexture(*m_Device, image.Pixels, {}, name);
			if (textures[i]) m_Textures.Register(name, textures[i]);
		}
	}

	for (size_t m = 0; m < data.Meshes.size(); ++m)
	{
		std::vector<Model::Part> parts;
		for (size_t p = 0; p < data.Meshes[m].Primitives.size(); ++p)
		{
			const ModelPrimitive& primitive = data.Meshes[m].Primitives[p];
			const std::string name = MeshName(path, m, p);

			Model::Part part;
			part.MeshAsset = m_Device
				? std::make_shared<Mesh>(*m_Device, primitive.Geometry.Vertices, primitive.Geometry.Indices, name)
				: std::make_shared<Mesh>(primitive.Geometry.Vertices, primitive.Geometry.Indices, name);
			m_Meshes.Register(name, part.MeshAsset);

			if (primitive.Material >= 0)
			{
				const ModelMaterial& material = data.Materials[size_t(primitive.Material)];
				part.Color = { LinearToSrgb(material.BaseColor.r), LinearToSrgb(material.BaseColor.g), LinearToSrgb(material.BaseColor.b), material.BaseColor.a };
				if (material.BaseColorImage >= 0) part.Texture = textures[size_t(material.BaseColorImage)];
			}
			parts.push_back(std::move(part));
		}
		model->Meshes.push_back(std::move(parts));
	}

	CLOG_INFO("[Assets] loaded '{}' ({} nodes, {} meshes, {} images)", path, data.Nodes.size(), data.Meshes.size(), data.Images.size());
	m_Models[path] = model;
	return model;
}
