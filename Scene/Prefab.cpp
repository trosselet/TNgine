#include "Prefab.h"

#include <filesystem>
#include <fstream>

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Render/Assets/AssetFile.h>

using namespace TNgine;

namespace
{
	constexpr const char* kFormat = "TNgine.Prefab";

	std::filesystem::path ToDiskPath(const std::string& path)
	{
		if (path.find("://") != std::string::npos)
		{
			if (auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(path)))
			{
				const std::string disk = resolved->String();
				return std::filesystem::path(std::u8string(disk.begin(), disk.end()));
			}
			return {};
		}
		return std::filesystem::path(std::u8string(path.begin(), path.end()));
	}
}

SceneSerializer::Json Prefab::Save(Scene& scene, Entity root, const SceneSerializerContext& context)
{
	SceneSerializer::Json entities = SceneSerializer::Json::array();
	if (root.IsValid())
	{
		SceneSerializer::WriteEntityTree(scene, root, context, entities);
	}

	if (!entities.empty())
	{
		// The root is placed by whoever instantiates it: no parent, no position.
		SceneSerializer::Json& first = entities.front();
		first.erase("parent");
		if (first.contains("components")) first["components"].erase("PrefabInstance");
		if (first.contains("components") && first["components"].contains("Transform"))
		{
			first["components"]["Transform"]["position"] = { 0.0, 0.0, 0.0 };
		}
	}

	SceneSerializer::Json data;
	data["format"] = kFormat;
	data["version"] = kFormatVersion;
	data["name"] = root.IsValid() ? root.GetName() : std::string();
	data["entities"] = std::move(entities);
	return data;
}

Entity Prefab::Instantiate(Scene& scene, const SceneSerializer::Json& prefab, const SceneSerializerContext& context,
	const glm::vec3& position, Entity parent, std::string* error)
{
	if (!prefab.is_object() || prefab.value("format", std::string()) != kFormat)
	{
		if (error) *error = "not a TNgine prefab";
		return {};
	}
	if (prefab.value("version", 0) > kFormatVersion)
	{
		if (error) *error = "prefab format v" + std::to_string(prefab.value("version", 0)) + " is newer than this engine";
		return {};
	}

	try
	{
		const std::vector<Entity> created = SceneSerializer::CreateEntities(scene, prefab.value("entities", SceneSerializer::Json::array()), context, false);
		if (created.empty())
		{
			if (error) *error = "empty prefab";
			return {};
		}

		Entity root = created.front();   // written parents first
		root.GetTransform().Position = position;
		if (parent.IsValid())
		{
			root.GetComponent<RelationshipComponent>().Parent = parent.GetHandle();
			parent.GetComponent<RelationshipComponent>().Children.push_back(root.GetHandle());
		}
		return root;
	}
	catch (const std::exception& e)
	{
		if (error) *error = std::string("invalid prefab data: ") + e.what();
		return {};
	}
}

bool Prefab::SaveToFile(Scene& scene, Entity root, const std::string& path, const SceneSerializerContext& context, std::string* error)
{
	const std::filesystem::path file = ToDiskPath(path);
	if (file.empty())
	{
		if (error) *error = "no folder mounted for " + path;
		return false;
	}

	std::error_code ec;
	std::filesystem::create_directories(file.parent_path(), ec);
	std::ofstream out(file, std::ios::binary | std::ios::trunc);
	if (!out)
	{
		if (error) *error = "cannot write " + file.generic_string();
		return false;
	}
	out << Save(scene, root, context).dump(2) << '\n';
	return static_cast<bool>(out);
}

bool Prefab::LoadFile(const std::string& path, SceneSerializer::Json& out, std::string* error)
{
	std::vector<byte> bytes;
	if (!ReadAssetFile(path, bytes))
	{
		if (error) *error = "cannot read " + path;
		return false;
	}
	try
	{
		out = SceneSerializer::Json::parse(bytes.begin(), bytes.end());
		return true;
	}
	catch (const std::exception& e)
	{
		if (error) *error = path + ": " + e.what();
		return false;
	}
}

// ------------------------------------------------------------------------------------------------
// PrefabLibrary
// ------------------------------------------------------------------------------------------------

Entity PrefabLibrary::Instantiate(Scene& scene, const std::string& path, const glm::vec3& position, Entity parent)
{
	auto it = m_Prefabs.find(path);
	if (it == m_Prefabs.end())
	{
		if (m_Failed.count(path)) return {};

		SceneSerializer::Json data;
		std::string error;
		if (!Prefab::LoadFile(path, data, &error))
		{
			CLOG_ERROR("[Prefab] {}", error);
			m_Failed[path] = true;
			return {};
		}
		it = m_Prefabs.emplace(path, std::move(data)).first;
	}

	std::string error;
	Entity root = Prefab::Instantiate(scene, it->second, m_Context, position, parent, &error);
	if (!root.IsValid())
	{
		CLOG_ERROR("[Prefab] '{}': {}", path, error);
		m_Prefabs.erase(it);
		m_Failed[path] = true;
		return root;
	}
	root.SetComponent<PrefabInstanceComponent>(path);   // a linked copy
	return root;
}

std::vector<Entity> PrefabLibrary::FindInstances(Scene& scene, const std::string& path)
{
	std::vector<Entity> instances;
	for (auto [handle, instance] : scene.View<PrefabInstanceComponent>().each())
	{
		if (instance.Path == path) instances.push_back(scene.Wrap(handle));
	}
	return instances;
}

bool PrefabLibrary::Save(Scene& scene, Entity root, const std::string& path, std::string* error)
{
	if (!Prefab::SaveToFile(scene, root, path, m_Context, error))
	{
		return false;
	}
	m_Failed.erase(path);
	m_Prefabs[path] = Prefab::Save(scene, root, m_Context);   // next instances use the new version
	return true;
}
