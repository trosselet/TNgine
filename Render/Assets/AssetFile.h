#ifndef ASSET_FILE_H__INCLUDED
#define ASSET_FILE_H__INCLUDED

#include <string>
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
}

#endif // !ASSET_FILE_H__INCLUDED
