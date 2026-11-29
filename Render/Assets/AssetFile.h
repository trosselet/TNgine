#ifndef ASSET_FILE_H__INCLUDED
#define ASSET_FILE_H__INCLUDED

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	// Reads a whole file: a virtual path ("Models://table.gltf") through the VFS,
	// anything else from the disk (tools, tests, absolute paths).
	bool ReadAssetFile(const std::string& path, std::vector<byte>& out);
	bool AssetFileExists(const std::string& path);

	// "Models://Table/table.gltf" -> "Models://Table" (works for virtual and disk paths).
	std::string AssetDirectory(const std::string& path);
	// Joins a relative reference (glTF uri) to a directory; keeps it as is when it is absolute.
	std::string AssetJoin(const std::string& directory, const std::string& relative);

	// Every file under a directory (recursively) whose path `accept`s, sorted, as paths in the
	// same form: "Models://" -> "Models://Table/table.gltf"; a disk directory -> disk paths.
	// A virtual directory is listed from its newest disk mount (the repository in dev builds).
	std::vector<std::string> ListAssetFiles(const std::string& directory, const std::function<bool(std::string_view)>& accept = {});

	// The direct content of a directory (not recursive), sorted, as paths in the same form as
	// `directory` ("Models://" -> folders "Models://Table", files "Models://rock.glb").
	// False when the directory does not exist.
	bool ListAssetFolder(const std::string& directory, std::vector<std::string>& folders, std::vector<std::string>& files);

	// Lower-case extension with the dot: "Models://a/B.GLB" -> ".glb" ("" when there is none).
	std::string AssetExtension(std::string_view path);
}

#endif // !ASSET_FILE_H__INCLUDED
