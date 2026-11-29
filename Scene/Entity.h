#ifndef SCENE_ENTITY_H__INCLUDED
#define SCENE_ENTITY_H__INCLUDED

#include <utility>

#include <entt/entt.hpp>

#include "Components.h"

namespace TNgine
{
	class Scene;

	// Lightweight handle (entity id + scene), cheap to copy.
	//   Entity e = scene.CreateEntity("Player");
	//   e.AddComponent<MeshRendererComponent>().MeshAsset = cube;
	//   e.GetComponent<TransformComponent>().Position.y = 1.0f;
	class Entity
	{
	public:
		Entity() = default;
		Entity(entt::entity handle, Scene* scene) : m_Handle(handle), m_Scene(scene) {}

		template<typename T, typename... Args>
		T& AddComponent(Args&&... args);

		// Adds or replaces.
		template<typename T, typename... Args>
		T& SetComponent(Args&&... args);

		template<typename T>
		T& GetComponent() const;

		template<typename T>
		T* TryGetComponent() const;

		template<typename T>
		bool HasComponent() const;

		template<typename T>
		void RemoveComponent();

		bool IsValid() const;
		explicit operator bool() const { return IsValid(); }

		const std::string& GetName() const { return GetComponent<TagComponent>().Name; }
		TransformComponent& GetTransform() const { return GetComponent<TransformComponent>(); }
		uint64 GetUUID() const { return GetComponent<IDComponent>().ID.GetID(); }

		Entity GetParent() const;
		void SetParent(Entity parent);
		const std::vector<entt::entity>& GetChildren() const { return GetComponent<RelationshipComponent>().Children; }

		entt::entity GetHandle() const { return m_Handle; }
		Scene* GetScene() const { return m_Scene; }

		bool operator==(const Entity& other) const { return m_Handle == other.m_Handle && m_Scene == other.m_Scene; }
		bool operator!=(const Entity& other) const { return !(*this == other); }

	private:
		entt::registry& Registry() const;

	private:
		entt::entity m_Handle = entt::null;
		Scene* m_Scene = nullptr;
	};
}

#endif // !SCENE_ENTITY_H__INCLUDED
