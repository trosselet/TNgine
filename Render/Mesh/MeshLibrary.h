#ifndef MESH_LIBRARY_H__INCLUDED
#define MESH_LIBRARY_H__INCLUDED

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Mesh.h"

namespace TNgine
{
	// Named meshes: scene files and scripts refer to meshes by name ("cube"), never by pointer.
	class MeshLibrary
	{
	public:
		// Registers the built-in primitives: "cube", "sphere", "plane".
		void RegisterPrimitives(RHIDevice& device)
		{
			Register("cube", MeshFactory::CreateCube(device));
			Register("sphere", MeshFactory::CreateSphere(device));
			Register("plane", MeshFactory::CreatePlane(device, 1.0f, 8));
		}

		void Register(const std::string& name, Ref<Mesh> mesh) { m_Meshes[name] = std::move(mesh); }

		Ref<Mesh> Get(std::string_view name) const
		{
			auto it = m_Meshes.find(std::string(name));
			return it != m_Meshes.end() ? it->second : nullptr;
		}

		// Reverse lookup (serialization). Empty if the mesh was not registered.
		std::string FindName(const Ref<Mesh>& mesh) const
		{
			for (const auto& [name, registered] : m_Meshes)
			{
				if (registered == mesh) return name;
			}
			return {};
		}

		std::vector<std::string> GetNames() const
		{
			std::vector<std::string> names;
			for (const auto& [name, mesh] : m_Meshes) names.push_back(name);
			return names;
		}

	private:
		std::unordered_map<std::string, Ref<Mesh>> m_Meshes;
	};
}

#endif // !MESH_LIBRARY_H__INCLUDED
