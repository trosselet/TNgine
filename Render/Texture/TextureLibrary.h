#ifndef TEXTURE_LIBRARY_H__INCLUDED
#define TEXTURE_LIBRARY_H__INCLUDED

#include <RHI/RHI.h>
#include <Render/Assets/AssetLibrary.h>

namespace TNgine
{
	// Named textures: a file path ("Textures://bricks.png") or a texture embedded in a model
	// ("Models://Table/table.glb#image0"). See AssetLibrary.
	using TextureLibrary = AssetLibrary<RHITexture>;
}

#endif // !TEXTURE_LIBRARY_H__INCLUDED
