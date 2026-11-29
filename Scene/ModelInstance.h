#ifndef MODEL_INSTANCE_H__INCLUDED
#define MODEL_INSTANCE_H__INCLUDED

#include <Render/Model/Model.h>

#include "Entity.h"
#include "Scene.h"

namespace TNgine
{
	// Places a model in a scene: one root entity (named after the file) and one entity per
	// model node, with its local transform. A node with one primitive gets a MeshRenderer;
	// several primitives (several materials) become child entities "<node> [i]".
	// The result is plain entities: edit, save and duplicate them like any other.
	Entity InstantiateModel(Scene& scene, const Model& model, Entity parent = {});
}

#endif // !MODEL_INSTANCE_H__INCLUDED
