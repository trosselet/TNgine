#include "Scene.h"

#include <algorithm>

#include <glm/gtx/matrix_decompose.hpp>

using namespace TNgine;

Scene::Scene()
{
	// Create the storage of every built-in component here, in the engine binary.
	// Hot-reloadable script modules (DLLs) touch these components too: if one of them
	// created a storage first, its vtable would point into the DLL and dangle after unloading.
	m_Registry.storage<IDComponent>();
	m_Registry.storage<TagComponent>();
	m_Registry.storage<TransformComponent>();
	m_Registry.storage<RelationshipComponent>();
	m_Registry.storage<CameraComponent>();
	m_Registry.storage<MeshRendererComponent>();
	m_Registry.storage<DirectionalLightComponent>();
	m_Registry.storage<PointLightComponent>();
	m_Registry.storage<SpotLightComponent>();
	m_Registry.storage<ScriptComponent>();
	m_Registry.storage<PrefabInstanceComponent>();
}

Scene::~Scene()
{
	// Let systems tear down their runtime state while every entity still exists.
	auto listeners = std::move(m_ShutdownListeners);
	for (auto& [owner, callback] : listeners)
	{
		callback();
	}

	m_Registry.clear();
}

Entity Scene::CreateEntity(const std::string& name, Entity parent)
{
	Entity entity(m_Registry.create(), this);
	entity.AddComponent<IDComponent>();
	entity.AddComponent<TagComponent>(name);
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<RelationshipComponent>();

	if (parent.IsValid())
	{
		entity.GetComponent<RelationshipComponent>().Parent = parent.GetHandle();
		parent.GetComponent<RelationshipComponent>().Children.push_back(entity.GetHandle());
	}

	return entity;
}

void Scene::DestroyEntity(Entity entity)
{
	if (entity.IsValid() && std::find(m_PendingDestroy.begin(), m_PendingDestroy.end(), entity.GetHandle()) == m_PendingDestroy.end())
	{
		m_PendingDestroy.push_back(entity.GetHandle());
	}
}

void Scene::Clear()
{
	m_PendingDestroy.clear();
	m_Environment = {};

	// Systems release their runtime state first (scripts get OnDestroy while every component of
	// their entity still exists); they stay registered and rebind on their next update.
	auto listeners = m_ShutdownListeners;
	for (auto& [owner, callback] : listeners)
	{
		callback();
	}

	m_Registry.clear();

	// Forget the released ids too: new entities number from 0 again, in creation order. A loaded
	// scene then gets the same handles (and the same hierarchy order) as when it was saved, so
	// save -> load -> save is identical (undo / redo compare snapshots). Old handles are invalid anyway.
	m_Registry.storage<entt::entity>().clear();

	m_Time = 0.0f;
}

void Scene::FlushDestroyed()
{
	// Destroying may queue nothing new, but copy anyway in case a destructor reacts.
	std::vector<entt::entity> pending;
	pending.swap(m_PendingDestroy);

	for (entt::entity handle : pending)
	{
		if (m_Registry.valid(handle))
		{
			DestroyImmediate(handle);
		}
	}
}

void Scene::DestroyImmediate(entt::entity handle)
{
	RelationshipComponent& relation = m_Registry.get<RelationshipComponent>(handle);

	// Children first (copy: the vector shrinks as they detach).
	const std::vector<entt::entity> children = relation.Children;
	for (entt::entity child : children)
	{
		if (m_Registry.valid(child))
		{
			DestroyImmediate(child);
		}
	}

	if (relation.Parent != entt::null && m_Registry.valid(relation.Parent))
	{
		auto& siblings = m_Registry.get<RelationshipComponent>(relation.Parent).Children;
		std::erase(siblings, handle);
	}

	m_Registry.destroy(handle);
}

Entity Scene::FindEntityByName(std::string_view name)
{
	for (auto [handle, tag] : m_Registry.view<TagComponent>().each())
	{
		if (tag.Name == name)
		{
			return Entity(handle, this);
		}
	}
	return {};
}

Entity Scene::FindEntityByUUID(uint64 uuid)
{
	for (auto [handle, id] : m_Registry.view<IDComponent>().each())
	{
		if (id.ID.GetID() == uuid)
		{
			return Entity(handle, this);
		}
	}
	return {};
}

Entity Scene::GetPrimaryCamera()
{
	for (auto [handle, camera] : m_Registry.view<CameraComponent>().each())
	{
		if (camera.Primary && IsActive(Entity(handle, this)))
		{
			return Entity(handle, this);
		}
	}
	return {};
}

bool Scene::IsActive(Entity entity) const
{
	for (Entity e = entity; e.IsValid(); e = e.GetParent())
	{
		const TagComponent* tag = m_Registry.try_get<TagComponent>(e.GetHandle());
		if (tag && !tag->Active) return false;
	}
	return entity.IsValid();
}

glm::mat4 Scene::GetWorldMatrix(Entity entity) const
{
	if (!entity.IsValid())
	{
		return glm::mat4(1.0f);
	}

	glm::mat4 world = m_Registry.get<TransformComponent>(entity.GetHandle()).GetLocalMatrix();
	entt::entity parent = m_Registry.get<RelationshipComponent>(entity.GetHandle()).Parent;

	while (parent != entt::null && m_Registry.valid(parent))
	{
		world = m_Registry.get<TransformComponent>(parent).GetLocalMatrix() * world;
		parent = m_Registry.get<RelationshipComponent>(parent).Parent;
	}

	return world;
}

void Scene::SetParent(Entity child, Entity parent)
{
	if (!child.IsValid() || child == parent)
	{
		return;
	}

	// Refuse cycles (parenting to one of its own descendants).
	for (Entity p = parent; p.IsValid(); p = p.GetParent())
	{
		if (p == child)
		{
			return;
		}
	}

	const glm::mat4 world = GetWorldMatrix(child);

	RelationshipComponent& relation = child.GetComponent<RelationshipComponent>();
	if (relation.Parent != entt::null && m_Registry.valid(relation.Parent))
	{
		std::erase(m_Registry.get<RelationshipComponent>(relation.Parent).Children, child.GetHandle());
	}

	relation.Parent = parent.IsValid() ? parent.GetHandle() : entt::null;

	glm::mat4 local = world;
	if (parent.IsValid())
	{
		parent.GetComponent<RelationshipComponent>().Children.push_back(child.GetHandle());
		local = glm::inverse(GetWorldMatrix(parent)) * world;
	}

	// Keep the world placement: rewrite the local transform.
	glm::vec3 scale, translation, skew;
	glm::vec4 perspective;
	glm::quat rotation;
	if (glm::decompose(local, scale, rotation, translation, skew, perspective))
	{
		TransformComponent& transform = child.GetTransform();
		transform.Position = translation;
		transform.Rotation = glm::eulerAngles(rotation);
		transform.Scale = scale;
	}
}

std::vector<Entity> Scene::GetRootEntities()
{
	std::vector<Entity> roots;
	for (auto [handle, relation] : m_Registry.view<RelationshipComponent>().each())
	{
		if (relation.Parent == entt::null)
		{
			roots.emplace_back(handle, this);
		}
	}
	// Stable, creation-ordered listing for UIs.
	std::sort(roots.begin(), roots.end(), [](const Entity& a, const Entity& b) { return a.GetHandle() < b.GetHandle(); });
	return roots;
}

// ---- Entity (non-template) ----

Entity Entity::GetParent() const
{
	if (!IsValid())
	{
		return {};
	}

	const entt::entity parent = GetComponent<RelationshipComponent>().Parent;
	return parent != entt::null ? Entity(parent, m_Scene) : Entity();
}

void Entity::SetParent(Entity parent)
{
	m_Scene->SetParent(*this, parent);
}

const char* TNgine::ToString(ToneMapping mode)
{
	switch (mode)
	{
	case ToneMapping::None: return "None";
	case ToneMapping::Neutral: return "Neutral";
	case ToneMapping::ACES: return "ACES";
	}
	return "Neutral";
}

ToneMapping TNgine::ToneMappingFromString(const char* name, ToneMapping fallback)
{
	const std::string_view text = name ? name : "";
	if (text == "None") return ToneMapping::None;
	if (text == "Neutral") return ToneMapping::Neutral;
	if (text == "ACES") return ToneMapping::ACES;
	return fallback;
}
