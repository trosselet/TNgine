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
	entity.AddComponent<RelationshipComponent>().Order = m_NextOrder++;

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
	// Where it was found last time, if it is still there (entities come and go, ids may be given
	// after the entity is made: the index is only a guess, checked each time).
	if (const auto found = m_FoundById.find(uuid); found != m_FoundById.end())
	{
		const IDComponent* id = m_Registry.valid(found->second) ? m_Registry.try_get<IDComponent>(found->second) : nullptr;
		if (id && id->ID.GetID() == uuid) return Entity(found->second, this);
		m_FoundById.erase(found);
	}
	if (m_FoundById.size() > 2 * m_Registry.view<IDComponent>().size() + 64) m_FoundById.clear();   // entities long gone
	for (auto [handle, id] : m_Registry.view<IDComponent>().each())
	{
		// (what the search passes is remembered too: the next ones find theirs at once)
		m_FoundById.try_emplace(id.ID.GetID(), handle).first->second = handle;
		if (id.ID.GetID() == uuid) return Entity(handle, this);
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

	return CachedWorld(entity.GetHandle()).World;
}

const TransformComponent::WorldCache& Scene::CachedWorld(entt::entity entity) const
{
	static uint64 s_Stamps = 0;   // every recomputed world gets a new stamp (unique: copies cannot collide)

	const TransformComponent& transform = m_Registry.get<TransformComponent>(entity);
	TransformComponent::WorldCache& cache = transform.Cache;
	entt::entity parent = m_Registry.get<RelationshipComponent>(entity).Parent;
	if (parent != entt::null && !m_Registry.valid(parent)) parent = entt::null;

	// The parent first (its own cache checked the same way, up to the root).
	const TransformComponent::WorldCache* parentCache = parent != entt::null ? &CachedWorld(parent) : nullptr;
	const uint64 parentStamp = parentCache ? parentCache->Stamp : 0;

	const bool localSame = cache.Stamp != 0 && cache.Position == transform.Position && cache.Rotation == transform.Rotation && cache.Scale == transform.Scale;
	if (!localSame)
	{
		cache.Position = transform.Position;
		cache.Rotation = transform.Rotation;
		cache.Scale = transform.Scale;
		cache.Local = transform.GetLocalMatrix();
	}
	if (!localSame || cache.Parent != parent || cache.ParentStamp != parentStamp)
	{
		cache.World = parentCache ? parentCache->World * cache.Local : cache.Local;
		cache.Parent = parent;
		cache.ParentStamp = parentStamp;
		cache.Stamp = ++s_Stamps;
	}
	return cache;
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
	// Hierarchy order (creation order unless moved), stable for equal orders.
	std::sort(roots.begin(), roots.end(), [this](const Entity& a, const Entity& b)
	{
		const uint64 oa = m_Registry.get<RelationshipComponent>(a.GetHandle()).Order;
		const uint64 ob = m_Registry.get<RelationshipComponent>(b.GetHandle()).Order;
		return oa != ob ? oa < ob : a.GetHandle() < b.GetHandle();
	});
	return roots;
}

std::vector<Entity> Scene::GetSiblings(Entity entity)
{
	if (!entity.IsValid()) return {};
	if (Entity parent = entity.GetParent())
	{
		std::vector<Entity> siblings;
		for (entt::entity child : parent.GetChildren()) siblings.emplace_back(child, this);
		return siblings;
	}
	return GetRootEntities();
}

Entity Scene::GetNextSibling(Entity entity)
{
	const std::vector<Entity> siblings = GetSiblings(entity);
	auto it = std::find(siblings.begin(), siblings.end(), entity);
	return it != siblings.end() && it + 1 != siblings.end() ? *(it + 1) : Entity();
}

bool Scene::MoveEntity(Entity entity, Entity parent, Entity before)
{
	if (!entity.IsValid() || entity == before) return entity.IsValid();
	for (Entity p = parent; p.IsValid(); p = p.GetParent())
	{
		if (p == entity) return false;   // under itself or one of its children
	}

	if (entity.GetParent() != parent) SetParent(entity, parent);   // keeps the world position

	if (parent.IsValid())
	{
		auto& children = parent.GetComponent<RelationshipComponent>().Children;
		std::erase(children, entity.GetHandle());
		auto at = before.IsValid() ? std::find(children.begin(), children.end(), before.GetHandle()) : children.end();
		children.insert(at, entity.GetHandle());
		return true;
	}

	// Roots: renumber them in their new order.
	std::vector<Entity> roots = GetRootEntities();
	std::erase(roots, entity);
	auto at = before.IsValid() ? std::find(roots.begin(), roots.end(), before) : roots.end();
	roots.insert(at, entity);
	uint64 order = 1;
	for (Entity root : roots) root.GetComponent<RelationshipComponent>().Order = order++;
	m_NextOrder = std::max(m_NextOrder, order);
	return true;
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

const char* TNgine::ToString(AntiAliasing mode)
{
	switch (mode)
	{
	case AntiAliasing::None: return "None";
	case AntiAliasing::FXAA: return "FXAA";
	case AntiAliasing::Temporal: return "Temporal";
	}
	return "Temporal";
}

AntiAliasing TNgine::AntiAliasingFromString(const char* name, AntiAliasing fallback)
{
	for (AntiAliasing mode : { AntiAliasing::None, AntiAliasing::FXAA, AntiAliasing::Temporal })
	{
		if (std::string_view(name ? name : "") == ToString(mode)) return mode;
	}
	return fallback;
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
