#ifndef GLTF_IMPORTER_H__INCLUDED
#define GLTF_IMPORTER_H__INCLUDED

#include <string>

#include "ModelData.h"

namespace TNgine
{
	// glTF 2.0 import (.gltf with external or embedded buffers, and binary .glb).
	//
	// Kept: node hierarchy and transforms of the default scene, triangle meshes (POSITION,
	// NORMAL, TEXCOORD_0, any index type), base colour factor and texture.
	// Missing normals are computed (smooth). Other primitive modes, skins, morph targets,
	// animations and other material channels are ignored for now.
	class GltfImporter
	{
	public:
		// path: virtual ("Models://Table/table.gltf") or disk path. External buffers and images
		// are read relative to it. warnings: non-fatal issues (ignored features...).
		static bool Import(const std::string& path, ModelData& out, std::string* error = nullptr, std::string* warnings = nullptr);
	};
}

#endif // !GLTF_IMPORTER_H__INCLUDED
