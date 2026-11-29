#include "AssetFile.h"

#include <filesystem>
#include <fstream>

#include <Platform/FileSystem/VirtualFileSystem.h>

using namespace TNgine;

namespace
{
	bool IsVirtual(const std::string& path) { return path.find("://") != std::string::npos; }
	bool IsSeparator(char c) { return c == '/' || c == '\\'; }
	std::filesystem::path ToPath(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
}

bool TNgine::ReadAssetFile(const std::string& path, std::vector<byte>& out)
{
	if (IsVirtual(path))
	{
		return FileSystem::VirtualFileSystem::Instance().ReadAll(FileSystem::Path(path), out);
	}

	std::ifstream file(ToPath(path), std::ios::binary | std::ios::ate);
	if (!file)
	{
		return false;
	}
	const std::streamsize size = file.tellg();
	file.seekg(0);
	out.resize(static_cast<size_t>(size));
	return size == 0 || static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()), size));
}

bool TNgine::AssetFileExists(const std::string& path)
{
	if (IsVirtual(path))
	{
		return FileSystem::VirtualFileSystem::Instance().Exists(FileSystem::Path(path));
	}
	std::error_code ec;
	return std::filesystem::is_regular_file(ToPath(path), ec);
}

std::string TNgine::AssetDirectory(const std::string& path)
{
	const size_t slash = path.find_last_of("/\\");
	const size_t root = path.find("://");
	if (slash == std::string::npos || (root != std::string::npos && slash < root + 3))
	{
		// "Models://table.gltf" -> "Models:/" + "/"; "table.gltf" -> "".
		return root != std::string::npos ? path.substr(0, root + 3) : std::string();
	}
	return path.substr(0, slash);
}

std::string TNgine::AssetJoin(const std::string& directory, const std::string& relative)
{
	if (directory.empty() || IsVirtual(relative) || ToPath(relative).is_absolute())
	{
		return relative;
	}

	std::string joined = directory;
	if (!IsSeparator(joined.back())) joined += '/';
	joined += relative;

	// Collapse "a/../" and "./" so the same file always gets the same name.
	const size_t root = joined.find("://");
	const size_t start = root != std::string::npos ? root + 3 : 0;
	std::vector<std::string> parts;
	std::string part;
	for (size_t i = start; i <= joined.size(); ++i)
	{
		if (i == joined.size() || IsSeparator(joined[i]))
		{
			if (part == "..") { if (!parts.empty() && parts.back() != "..") parts.pop_back(); else parts.push_back(part); }
			else if (!part.empty() && part != ".") parts.push_back(part);
			part.clear();
		}
		else
		{
			part += joined[i];
		}
	}

	std::string result = joined.substr(0, start);
	const bool leadingSlash = start == 0 && !joined.empty() && IsSeparator(joined[0]);
	if (leadingSlash) result += '/';
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (i) result += '/';
		result += parts[i];
	}
	return result;
}
