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

	constexpr std::string_view kLinearSuffix = "?linear";

	float LinearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }
	glm::vec3 LinearToSrgb(const glm::vec3& c) { return { LinearToSrgb(c.r), LinearToSrgb(c.g), LinearToSrgb(c.b) }; }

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
		const std::string model = ModelOf(StripLinear(name));
		if (!model.empty())
		{
			LoadModel(model);   // registers its textures, linear ones included
			return nullptr;
		}
		const std::string path(StripLinear(name));
		const std::string key(name);
		if (!m_Device || !IsImageFile(path) || m_Failed.count(key)) return nullptr;

		TextureLoadOptions options;
		options.SRGB = !IsLinearName(name);
		Ref<RHITexture> texture = ImageLoader::LoadTexture(*m_Device, path, options);
		if (!texture) m_Failed.insert(key);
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

std::string AssetManager::LinearName(const std::string& textureName)
{
	return IsLinearName(textureName) ? textureName : textureName + std::string(kLinearSuffix);
}

bool AssetManager::IsLinearName(std::string_view textureName)
{
	return textureName.size() >= kLinearSuffix.size() && textureName.substr(textureName.size() - kLinearSuffix.size()) == kLinearSuffix;
}

std::string_view AssetManager::StripLinear(std::string_view textureName)
{
	return IsLinearName(textureName) ? textureName.substr(0, textureName.size() - kLinearSuffix.size()) : textureName;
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
	model->Skins = data.Skins;
	model->Animations = data.Animations;

	// Textures, created on first use: a separate image file is shared by name with everything
	// else that uses it; an image used both as colour and as data gets one texture of each kind.
	std::vector<Ref<RHITexture>> colorTextures(data.Images.size()), linearTextures(data.Images.size());
	auto texture = [&](int index, bool srgb) -> Ref<RHITexture>
	{
		if (index < 0 || size_t(index) >= data.Images.size()) return nullptr;
		Ref<RHITexture>& slot = srgb ? colorTextures[size_t(index)] : linearTextures[size_t(index)];
		if (slot) return slot;

		const ModelImage& image = data.Images[size_t(index)];
		std::string name = image.SourcePath.empty() ? ImageName(path, size_t(index)) : image.SourcePath;
		if (!srgb) name = LinearName(name);
		if (m_Textures.Contains(name))
		{
			slot = m_Textures.Get(name);
		}
		else if (m_Device && image.Pixels.IsValid())
		{
			TextureLoadOptions options;
			options.SRGB = srgb;
			slot = ImageLoader::CreateTexture(*m_Device, image.Pixels, options, name);
			if (slot) m_Textures.Register(name, slot);
		}
		return slot;
	};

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
			if (!primitive.Geometry.Skin.empty()) part.MeshAsset->SetSkin(m_Device, primitive.Geometry.Skin, primitive.Geometry.SkinPerVertex);
			if (!primitive.Geometry.Morphs.empty()) part.MeshAsset->SetMorphTargets(m_Device, primitive.Geometry.Morphs);
			m_Meshes.Register(name, part.MeshAsset);

			if (primitive.Material >= 0)
			{
				const ModelMaterial& source = data.Materials[size_t(primitive.Material)];
				MaterialParams& material = part.Material;
				material.Color = glm::vec4(LinearToSrgb(glm::vec3(source.BaseColor)), source.BaseColor.a);
				material.Texture = texture(source.BaseColorImage, true);
				material.Metallic = source.Metallic;
				material.Roughness = source.Roughness;
				material.MetallicRoughnessMap = texture(source.MetallicRoughnessImage, false);
				material.NormalMap = texture(source.NormalImage, false);
				material.NormalScale = source.NormalScale;
				material.OcclusionMap = texture(source.OcclusionImage, false);
				material.OcclusionStrength = source.OcclusionStrength;
				material.EmissiveMap = texture(source.EmissiveImage, true);
				material.Alpha = AlphaModeFromString(source.AlphaMode);
				material.AlphaCutoff = source.AlphaCutoff;
				material.DoubleSided = source.DoubleSided;

				// HDR emissive (KHR_materials_emissive_strength): sRGB colour <= 1 times a strength.
				const float peak = std::max({ source.Emissive.r, source.Emissive.g, source.Emissive.b });
				material.EmissiveStrength = std::max(peak, 1.0f);
				material.Emissive = LinearToSrgb(source.Emissive / material.EmissiveStrength);
			}
			parts.push_back(std::move(part));
		}
		model->Meshes.push_back(std::move(parts));
		model->MorphWeights.push_back(data.Meshes[m].MorphWeights);
	}

	CLOG_INFO("[Assets] loaded '{}' ({} nodes, {} meshes, {} images)", path, data.Nodes.size(), data.Meshes.size(), data.Images.size());
	m_Models[path] = model;
	return model;
}
