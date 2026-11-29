#ifndef MESH_LIBRARY_H__INCLUDED
#define MESH_LIBRARY_H__INCLUDED

#include <Render/Assets/AssetLibrary.h>

#include "Mesh.h"

namespace TNgine
{
	// Named meshes ("cube", "Models://Table/table.gltf#0.0"). See AssetLibrary.
	class MeshLibrary : public AssetLibrary<Mesh>
	{
	public:
		// Registers the built-in primitives: "cube", "sphere", "plane".
		void RegisterPrimitives(RHIDevice& device)
		{
			Register("cube", MeshFactory::CreateCube(device));
			Register("sphere", MeshFactory::CreateSphere(device));
			Register("plane", MeshFactory::CreatePlane(device, 1.0f, 8));
		}
	};
}

#endif // !MESH_LIBRARY_H__INCLUDED
