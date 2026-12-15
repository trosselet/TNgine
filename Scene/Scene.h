#ifndef SCENE_H__INCLUDED
#define SCENE_H__INCLUDED

#include <functional>
#include <string>
#include <unordered_map>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/entt.hpp>

#include "Entity.h"
#include "SceneEnvironment.h"

namespace TNgine
{
	// A world of entities (EnTT registry) with names, transforms and a hierarchy.
	// Systems (rendering, scripting, physics, ...) read it through views:
	//   for (auto [handle, transform, mesh] : scene.View<TransformComponent, MeshRendererComponent>().each()) { ... }
	class Scene
	{
	public:
		Scene();
		~Scene();

		Scene(const Scene&) = delete;
		Scene& operator=(const Scene&) = delete;

		// Every entity gets ID, Tag, Transform and Relationship components.
		Entity CreateEntity(const std::string& name = "Entity", Entity parent = {});

		// Destroys the entity and its children at the end of the frame (safe during iteration).
		void DestroyEntity(Entity entity);
		void FlushDestroyed();

		// Destroys every entity now (systems are notified through component destruction).
		// Every Entity handle kept from before becomes meaningless (ids restart): keep UUIDs instead.
		void Clear();

		const std::string& GetName() const { return m_Name; }
		void SetName(const std::string& name) { m_Name = name; }

		// Exposure, tone mapping, bloom (saved with the scene; reset by Clear()).
		SceneEnvironment& GetEnvironment() { return m_Environment; }
		const SceneEnvironment& GetEnvironment() const { return m_Environment; }

		Entity FindEntityByName(std::string_view name);
		Entity FindEntityByUUID(uint64 uuid);
		Entity GetPrimaryCamera();   // the first active camera marked Primary

		// Active in the hierarchy: the entity and every parent are active (TagComponent::Active).
		bool IsActive(Entity entity) const;

		Entity Wrap(entt::entity handle) { return Entity(handle, this); }

		// Hierarchy
		void SetParent(Entity child, Entity parent);   // parent may be invalid (detach); keeps the world position
		// The entity's world matrix. Cached per transform: recomputed only when its position,
		// rotation, scale or a parent's world changed (deep hierarchies stay cheap).
		glm::mat4 GetWorldMatrix(Entity entity) const;
		glm::vec3 GetWorldPosition(Entity entity) const { return glm::vec3(GetWorldMatrix(entity)[3]); }
		std::vector<Entity> GetRootEntities();   // in hierarchy order

		// Hierarchy order: moves `entity` under `parent` (invalid: a root) right before its
		// sibling `before` (invalid: last). Keeps the world position. False for a cycle.
		bool MoveEntity(Entity entity, Entity parent, Entity before = {});
		// The entity and its siblings, in order (the roots for a root).
		std::vector<Entity> GetSiblings(Entity entity);
		Entity GetNextSibling(Entity entity);

		template<typename... Components>
		auto View() { return m_Registry.view<Components...>(); }

		entt::registry& GetRegistry() { return m_Registry; }
		const entt::registry& GetRegistry() const { return m_Registry; }

		size_t GetEntityCount() const { return m_Registry.view<IDComponent>().size(); }

		float GetTime() const { return m_Time; }
		void AdvanceTime(float dt) { m_Time += dt; }

		// Systems holding per-entity runtime state (scripting, physics, ...) register here
		// to release it while the scene is still intact, before its registry is cleared
		// (on destruction and on Clear()).
		void AddShutdownListener(const void* owner, std::function<void()> callback) { m_ShutdownListeners.push_back({ owner, std::move(callback) }); }
		void RemoveShutdownListener(const void* owner) { std::erase_if(m_ShutdownListeners, [owner](const auto& l) { return l.first == owner; }); }

	private:
		void DestroyImmediate(entt::entity entity);
		const TransformComponent::WorldCache& CachedWorld(entt::entity entity) const;

	private:
		std::vector<std::pair<const void*, std::function<void()>>> m_ShutdownListeners;
		entt::registry m_Registry;
		std::unordered_map<uint64, entt::entity> m_FoundById;   // FindEntityByUUID: where each was last seen
		std::vector<entt::entity> m_PendingDestroy;
		uint64 m_NextOrder = 1;   // RelationshipComponent::Order of new entities: last
		float m_Time = 0.0f;
		std::string m_Name = "Untitled";
		SceneEnvironment m_Environment;
	};

	// ---- Entity template implementations ----

	inline entt::registry& Entity::Registry() const { return m_Scene->GetRegistry(); }

	template<typename T, typename... Args>
	T& Entity::AddComponent(Args&&... args)
	{
		return Registry().emplace<T>(m_Handle, std::forward<Args>(args)...);
	}

	template<typename T, typename... Args>
	T& Entity::SetComponent(Args&&... args)
	{
		return Registry().emplace_or_replace<T>(m_Handle, std::forward<Args>(args)...);
	}

	template<typename T>
	T& Entity::GetComponent() const
	{
		return Registry().get<T>(m_Handle);
	}

	template<typename T>
	T* Entity::TryGetComponent() const
	{
		return IsValid() ? Registry().try_get<T>(m_Handle) : nullptr;
	}

	template<typename T>
	bool Entity::HasComponent() const
	{
		return IsValid() && Registry().all_of<T>(m_Handle);
	}

	template<typename T>
	void Entity::RemoveComponent()
	{
		Registry().remove<T>(m_Handle);
	}

	inline bool Entity::IsValid() const
	{
		return m_Scene && m_Handle != entt::null && m_Scene->GetRegistry().valid(m_Handle);
	}
}

#endif // !SCENE_H__INCLUDED
