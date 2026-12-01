#include "MaterialAsset.h"

#include <filesystem>
#include <fstream>

#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Render/Assets/AssetFile.h>

namespace TNgine::MaterialAsset
{
	namespace
	{
		using Json = SceneSerializer::Json;
		constexpr const char* kFormat = "TNgine.Material";
		constexpr int kVersion = 1;

		Json Vec(const glm::vec3& v) { return Json::array({ v.x, v.y, v.z }); }
		Json Vec(const glm::vec4& v) { return Json::array({ v.x, v.y, v.z, v.w }); }

		glm::vec3 Read3(const Json& j, const char* key, const glm::vec3& fallback)
		{
			if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3) return fallback;
			return { j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>() };
		}

		glm::vec4 Read4(const Json& j, const char* key, const glm::vec4& fallback)
		{
			if (!j.contains(key) || !j[key].is_array() || j[key].size() < 4) return fallback;
			return { j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>(), j[key][3].get<float>() };
		}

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

	Json Save(const MaterialParams& m, const SceneSerializerContext& context)
	{
		Json j;
		j["format"] = kFormat;
		j["version"] = kVersion;
		j["color"] = Vec(m.Color);
		j["metallic"] = m.Metallic;
		j["roughness"] = m.Roughness;
		j["normalScale"] = m.NormalScale;
		j["occlusionStrength"] = m.OcclusionStrength;
		j["emissive"] = Vec(m.Emissive);
		j["emissiveStrength"] = m.EmissiveStrength;
		j["alphaMode"] = ToString(m.Alpha);
		j["alphaCutoff"] = m.AlphaCutoff;
		j["doubleSided"] = m.DoubleSided;
		for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
		{
			const Ref<RHITexture>& texture = m.*slot.Member;
			const std::string name = texture && context.Textures ? context.Textures->FindName(texture) : std::string();
			if (!name.empty()) j[slot.Key] = name;
		}
		return j;
	}

	bool Load(const Json& j, MaterialParams& out, const SceneSerializerContext& context, std::string* error)
	{
		if (!j.is_object() || j.value("format", std::string()) != kFormat)
		{
			if (error) *error = "not a TNgine material";
			return false;
		}
		try
		{
			const MaterialParams defaults;
			MaterialParams m;
			m.Color = Read4(j, "color", defaults.Color);
			m.Metallic = j.value("metallic", defaults.Metallic);
			m.Roughness = j.value("roughness", defaults.Roughness);
			m.NormalScale = j.value("normalScale", defaults.NormalScale);
			m.OcclusionStrength = j.value("occlusionStrength", defaults.OcclusionStrength);
			m.Emissive = Read3(j, "emissive", defaults.Emissive);
			m.EmissiveStrength = j.value("emissiveStrength", defaults.EmissiveStrength);
			m.Alpha = AlphaModeFromString(j.value("alphaMode", std::string()));
			m.AlphaCutoff = j.value("alphaCutoff", defaults.AlphaCutoff);
			m.DoubleSided = j.value("doubleSided", defaults.DoubleSided);
			for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
			{
				const std::string name = j.value(slot.Key, std::string());
				if (!name.empty() && context.Textures) m.*slot.Member = context.Textures->Get(name);
			}
			out = m;
			return true;
		}
		catch (const std::exception& e)
		{
			if (error) *error = std::string("invalid material: ") + e.what();
			return false;
		}
	}

	bool SaveToFile(const MaterialParams& material, const std::string& path, const SceneSerializerContext& context, std::string* error)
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
		out << Save(material, context).dump(2) << '\n';
		return static_cast<bool>(out);
	}

	bool LoadFile(const std::string& path, MaterialParams& out, const SceneSerializerContext& context, std::string* error)
	{
		std::vector<byte> bytes;
		if (!ReadAssetFile(path, bytes))
		{
			if (error) *error = "cannot read " + path;
			return false;
		}
		try
		{
			return Load(Json::parse(bytes.begin(), bytes.end()), out, context, error);
		}
		catch (const std::exception& e)
		{
			if (error) *error = path + ": " + e.what();
			return false;
		}
	}

	bool SameParams(const MaterialParams& a, const MaterialParams& b)
	{
		if (a.Color != b.Color || a.Metallic != b.Metallic || a.Roughness != b.Roughness || a.NormalScale != b.NormalScale ||
			a.OcclusionStrength != b.OcclusionStrength || a.Emissive != b.Emissive || a.EmissiveStrength != b.EmissiveStrength ||
			a.Alpha != b.Alpha || a.AlphaCutoff != b.AlphaCutoff || a.DoubleSided != b.DoubleSided)
		{
			return false;
		}
		for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
		{
			if (a.*slot.Member != b.*slot.Member) return false;
		}
		return true;
	}
}
