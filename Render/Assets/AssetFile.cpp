#include "AssetFile.h"

#include <algorithm>
#include <cctype>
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

std::vector<std::string> TNgine::ListAssetFiles(const std::string& directory, const std::function<bool(std::string_view)>& accept)
{
	std::filesystem::path disk;
	std::string prefix = directory;
	if (IsVirtual(directory))
	{
		const auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(directory));
		if (!resolved) return {};
		disk = ToPath(resolved->String());
	}
	else
	{
		disk = ToPath(directory);
	}
	if (!prefix.empty() && !IsSeparator(prefix.back()) && prefix.substr(prefix.size() >= 3 ? prefix.size() - 3 : 0) != "://") prefix += '/';

	std::vector<std::string> files;
	std::error_code ec;
	if (!std::filesystem::is_directory(disk, ec)) return files;
	for (auto it = std::filesystem::recursive_directory_iterator(disk, std::filesystem::directory_options::skip_permission_denied, ec);
		it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
	{
		if (ec) break;
		if (!it->is_regular_file(ec)) continue;
		const std::u8string relative = std::filesystem::relative(it->path(), disk, ec).generic_u8string();
		const std::string path = prefix + std::string(relative.begin(), relative.end());
		if (!accept || accept(path)) files.push_back(path);
	}
	std::sort(files.begin(), files.end());
	return files;
}

std::string TNgine::AssetExtension(std::string_view path)
{
	const size_t slash = path.find_last_of("/\\");
	const size_t dot = path.rfind('.');
	if (dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash)) return {};
	std::string extension(path.substr(dot));
	std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return extension;
}

bool TNgine::ListAssetFolder(const std::string& directory, std::vector<std::string>& folders, std::vector<std::string>& files)
{
	folders.clear();
	files.clear();

	std::filesystem::path disk;
	if (IsVirtual(directory))
	{
		const auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(directory));
		if (!resolved) return false;
		disk = ToPath(resolved->String());
	}
	else
	{
		disk = ToPath(directory);
	}

	std::error_code ec;
	if (!std::filesystem::is_directory(disk, ec)) return false;

	std::string prefix = directory;
	const bool endsWithRoot = prefix.size() >= 3 && prefix.compare(prefix.size() - 3, 3, "://") == 0;
	if (!prefix.empty() && !IsSeparator(prefix.back()) && !endsWithRoot) prefix += '/';

	for (auto it = std::filesystem::directory_iterator(disk, std::filesystem::directory_options::skip_permission_denied, ec);
		it != std::filesystem::directory_iterator(); it.increment(ec))
	{
		if (ec) break;
		const std::u8string name = it->path().filename().u8string();
		const std::string path = prefix + std::string(name.begin(), name.end());
		if (it->is_directory(ec)) folders.push_back(path);
		else if (it->is_regular_file(ec)) files.push_back(path);
	}
	std::sort(folders.begin(), folders.end());
	std::sort(files.begin(), files.end());
	return true;
}
