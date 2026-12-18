// Editor hierarchy (Unity / Unreal style): foldable tree, search, drag to re-parent, right-click
// menus, double-click to rename, and the entity commands they use (create, focus, copy / paste).

#include "EditorLayer.h"
#include "EditorStyle.h"

#include <Scene/PrefabOverrides.h>
#include <Scene/Terrain.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <cctype>

#include <Engine/TNgine.h>
#include <Scene/ModelInstance.h>

using namespace TNgine;

namespace
{
	std::string Lower(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		return text;
	}

	// Is `entity` `ancestor` or one of its descendants? (no parenting loops)
	bool IsSelfOrDescendant(Entity entity, Entity ancestor)
	{
		for (Entity e = entity; e; e = e.GetParent())
		{
			if (e == ancestor) return true;
		}
		return false;
	}
}

// ------------------------------------------------------------------------------------------------
// Tree
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawHierarchy(UI::Context& ui)
{
	m_VisibleEntities.clear();
	const UI::Theme& theme = ui.GetTheme();
	ui.BeginRow(4.0f);
	ui.InputText("###hierarchy_search", m_HierarchySearch, { .Placeholder = "Search..." });
	if (ui.Button("###hierarchy_add", { .Width = UI::Size::Fixed(26.0f), .Height = 24.0f, .Icon = UI::Icon::Plus, .IconColor = UI::Color::Hex(0x5FBF3F) })) ui.OpenPopup("##create_menu");
	ui.SetTooltip("Add an entity");
	ui.EndRow();

	// The columns' names.
	UI::BoxStyle columns;
	columns.Dir = UI::Direction::Row;
	columns.Width = UI::Size::Grow();
	columns.Height = UI::Size::Fixed(20.0f);
	columns.Pad = UI::Padding::XY(6.0f, 0.0f);
	columns.Gap = 8.0f;
	columns.CrossAlign = UI::Align::Center;
	columns.Background = theme.Header;
	ui.BeginBox({}, columns);
	ui.Symbol(UI::Icon::Eye, 12.0f, theme.TextDim);
	ui.Text("Name", 12.0f, theme.TextDim);
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.Text("Type", 12.0f, theme.TextDim);
	ui.EndBox();

	// The rows in order (the tree flattened, folded branches left out), then only those on screen
	// are built: a scene of thousands of entities costs the few dozen rows the panel shows.
	struct Row { Entity Item; int Depth; bool Recursive; };
	std::vector<Row> rows;
	std::map<std::string, int> summarised;
	const std::string search = Lower(m_HierarchySearch);
	if (!search.empty())
	{
		// Flat list of matches, any depth.
		for (auto [handle, tag] : m_Scene.View<TagComponent>().each())
		{
			if (Lower(tag.Name).find(search) == std::string::npos) continue;
			rows.push_back({ m_Scene.Wrap(handle), 0, false });
		}
	}
	else
	{
		auto collect = [&](auto&& self, Entity entity, int depth) -> void
		{
			rows.push_back({ entity, depth, true });
			if (m_CollapsedEntities.count(entity.GetUUID())) return;
			for (entt::entity child : entity.GetChildren()) self(self, m_Scene.Wrap(child), depth + 1);
		};
		// Many root entities with the same name (spawned at runtime: bullets, crates...) are
		// summarised instead of listed one by one.
		const std::vector<Entity> roots = m_Scene.GetRootEntities();
		std::map<std::string, int> nameCounts;
		for (Entity root : roots) ++nameCounts[root.GetName()];
		for (Entity root : roots)
		{
			const std::string& name = root.GetName();
			if (nameCounts[name] > 6 && root != m_Selected) { ++summarised[name]; continue; }
			collect(collect, root, 0);
		}
	}
	for (const Row& row : rows) m_VisibleEntities.push_back(row.Item.GetUUID());   // keyboard moves, ranges: all of them

	const float pitch = EditorStyle::kRowHeight;
	int first = 0, last = std::min<int>(static_cast<int>(rows.size()), 64) - 1;   // before the first layout
	UI::Rect bounds, visible;
	if (ui.GetBoxRect("##hierarchy_rows", bounds) && ui.GetBoxVisibleRect("##hierarchy_rows", visible))
	{
		first = std::max(0, static_cast<int>(std::floor((visible.Y - bounds.Y) / pitch)) - 2);
		last = std::min(static_cast<int>(rows.size()) - 1, static_cast<int>(std::ceil((visible.Y + visible.H - bounds.Y) / pitch)) + 2);
	}
	UI::BoxStyle list;
	list.Dir = UI::Direction::Column;
	list.Width = UI::Size::Grow();
	list.Height = UI::Size::Fixed(std::max(pitch * static_cast<float>(rows.size()), 1.0f));
	ui.BeginBox("##hierarchy_rows", list);
	if (first > 0) ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(pitch * static_cast<float>(first)));
	for (int i = first; i <= last && i < static_cast<int>(rows.size()); ++i)
	{
		if (rows[static_cast<size_t>(i)].Item.IsValid()) DrawEntityRow(ui, rows[static_cast<size_t>(i)].Item, rows[static_cast<size_t>(i)].Depth, rows[static_cast<size_t>(i)].Recursive, (i & 1) != 0);
	}
	ui.EndBox();
	if (!search.empty() && rows.empty()) ui.LabelDim("No entity matches");
	for (const auto& [name, count] : summarised)
	{
		ui.LabelDim(std::to_string(count) + " x " + name);
	}

	// Menus (opened by the rows, or by a right click on the empty part of the panel).
	if (m_OpenEntityMenu)
	{
		ui.OpenPopup("##entity_menu");
		m_OpenEntityMenu = false;
	}
	DrawHierarchyMenus(ui);
}

void EditorLayer::DrawEntityRow(UI::Context& ui, Entity entity, int depth, bool recursive, bool odd)
{
	const UI::Theme& t = ui.GetTheme();
	const uint64 uuid = entity.GetUUID();
	const bool hasChildren = recursive && !entity.GetChildren().empty();
	const bool collapsed = m_CollapsedEntities.count(uuid) != 0;

	ui.PushID(static_cast<int32>(entt::to_integral(entity.GetHandle())));

	// The row is a drop target. An entity dropped on its top edge goes before it, on its bottom
	// edge after it (first child when the row is open), in the middle: becomes its child.
	enum class DropZone { None, Before, Inside, After };
	const UI::DragPayload* drag = ui.GetDragPayload();
	const bool entityHover = ui.IsDropHovered("##row", "entity") && drag && drag->Data != std::to_string(uuid);
	DropZone zone = DropZone::None;
	UI::Rect rowRect;
	if (entityHover && ui.GetBoxRect("##row", rowRect) && rowRect.H > 0.0f)
	{
		const float f = (ui.GetMousePosition().Y - rowRect.Y) / rowRect.H;
		zone = f < 0.3f ? DropZone::Before : f > 0.7f ? DropZone::After : DropZone::Inside;
	}
	const bool afterAsFirstChild = hasChildren && !collapsed;
	const bool dropHover = zone == DropZone::Inside || ui.IsDropHovered("##row", "asset");
	UI::BoxStyle row;
	row.Dir = UI::Direction::Row;
	row.Width = UI::Size::Grow();
	row.Height = UI::Size::Fixed(EditorStyle::kRowHeight);   // the list's pitch (DrawHierarchy builds only the rows on screen)
	row.Pad = UI::Padding::XY(3.0f, 0.0f);
	row.Gap = 3.0f;
	row.CrossAlign = UI::Align::Center;
	row.ClipChildren = true;
	const bool chosen = IsSelected(entity), active = m_Scene.IsActive(entity);
	const bool hovered = ui.PeekInteraction("###entity").Hovered || ui.PeekInteraction("###eye").Hovered;
	row.Background = dropHover ? t.Accent.WithAlpha(0.45f) : chosen ? (entity == m_Selected ? t.Accent : t.Accent.WithAlpha(0.6f)) : hovered ? t.RowHover : odd ? t.RowOdd : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
	ui.BeginBox("##row", row);

	if (zone == DropZone::Before || zone == DropZone::After)
	{
		// Insertion line, at the depth the entity will have.
		const int lineDepth = zone == DropZone::After && afterAsFirstChild ? depth + 1 : depth;
		UI::BoxStyle line;
		line.Floating = true;
		line.Anchor = { 0.0f, zone == DropZone::Before ? 0.0f : 1.0f };
		line.Pivot = { 0.0f, 0.5f };
		line.Offset = { 13.0f * lineDepth + 40.0f, 0.0f };
		line.Width = UI::Size::Fixed(std::max(rowRect.W - line.Offset.X, 8.0f));   // ends with the row
		line.Height = UI::Size::Fixed(3.0f);
		line.Radius = 1.5f;
		line.Background = t.Accent;
		ui.BeginBox("##insert", line);
		ui.EndBox();
	}

	// The eye: shown or not (seen when it is closed, or under the mouse).
	{
		const bool own = entity.GetComponent<TagComponent>().Active;
		if (ui.Button("###eye", { .Width = UI::Size::Fixed(18.0f), .Height = 18.0f, .Icon = own ? UI::Icon::Eye : UI::Icon::EyeOff, .Flat = true, .IconSize = 13.0f,
			.IconColor = !own ? t.TextDim : t.Text.WithAlpha(hovered || chosen ? 0.75f : 0.22f) })) entity.GetComponent<TagComponent>().Active = !own;
		ui.SetTooltip(own ? "Hide it, and its children (inactive: not drawn, scripts paused)" : "Show it again");
	}
	if (depth > 0) ui.Spacer(UI::Size::Fixed(13.0f * static_cast<float>(depth)), UI::Size::Fixed(1.0f));
	if (hasChildren)
	{
		if (ui.Button("###fold", { .Width = UI::Size::Fixed(14.0f), .Height = 18.0f, .Icon = collapsed ? UI::Icon::CaretRight : UI::Icon::CaretDown, .Flat = true, .IconSize = 10.0f, .TextColor = chosen ? t.AccentText : UI::Color(0.0f, 0.0f, 0.0f, 0.0f) }))
		{
			if (collapsed) m_CollapsedEntities.erase(uuid);
			else m_CollapsedEntities.insert(uuid);
		}
	}
	else
	{
		ui.Spacer(UI::Size::Fixed(14.0f), UI::Size::Fixed(1.0f));
	}
	const EditorStyle::Kind kind = EditorStyle::KindOf(entity);
	const bool prefab = entity.HasComponent<PrefabInstanceComponent>();
	ui.Symbol(kind.Icon, 14.0f, (chosen ? t.AccentText : kind.Color).WithAlpha(active ? 1.0f : 0.45f));

	if (m_RenamingEntity == uuid)
	{
		// Inline rename: Enter or a click elsewhere applies it, Escape cancels.
		if (m_RenameFocusPending)
		{
			ui.SetKeyboardFocus("###rename");
			m_RenameFocusPending = false;
		}
		ui.InputText("###rename", m_RenameBuffer, { .MaxLength = 64 });
		const bool submitted = ui.IsLastItemSubmitted();
		const bool escape = Input::IsKeyDown(Key::Escape);
		if (submitted || (!ui.WantsKeyboard() && !escape))
		{
			if (!m_RenameBuffer.empty()) entity.GetComponent<TagComponent>().Name = m_RenameBuffer;
			m_RenamingEntity = 0;
		}
		else if (escape)
		{
			m_RenamingEntity = 0;
		}
	}
	else
	{
		std::string label = entity.GetName();
		if (ui.Button(label + "###entity", { .Width = UI::Size::Grow(), .Height = EditorStyle::kRowHeight, .AlignLeft = true, .Dim = !active, .Flat = true, .TextColor = chosen ? t.AccentText.WithAlpha(active ? 1.0f : 0.6f) : UI::Color(0.0f, 0.0f, 0.0f, 0.0f), .Padding = 2.0f }))
		{
			// Ctrl: add / remove, Shift: a range, plain click: only this one.
			const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
			const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
			ClickSelect(entity, ctrl, shift);
			m_InspectAsset = false;
			m_FocusPanel = Panel::Hierarchy;
		}
		std::string tip = entity.GetName();
		if (prefab) tip += "  -  prefab copy";
		if (auto* script = entity.TryGetComponent<ScriptComponent>()) tip += "  -  " + script->ClassName;
		if (!entity.GetChildren().empty()) tip += "  -  " + std::to_string(entity.GetChildren().size()) + " child(ren)";
		ui.SetTooltip(tip + "\nDouble-click / F2 rename, Ctrl / Shift click to select several\nDrag onto a row: child; onto its top / bottom edge: reorder");
		if (ui.IsLastItemDoubleClicked())
		{
			BeginRename(entity);
		}
		if (ui.IsLastItemRightClicked())
		{
			if (!IsSelected(entity)) ClickSelect(entity, false, false);   // keeps a multi-selection
			m_OpenEntityMenu = true;
		}
		// Drag onto another row (re-parent), the panel's empty part (un-parent) or the content
		// browser (save as a prefab).
		ui.BeginDragSource("entity", std::to_string(uuid), entity.GetName());
		const auto* script = entity.TryGetComponent<ScriptComponent>();
		ui.Text(prefab ? "Prefab" : script ? script->ClassName : kind.Name, 12.0f, chosen ? t.AccentText.WithAlpha(0.8f) : script ? UI::Color::Hex(0x7BD389) : prefab ? UI::Color::Hex(0x6FB7F2) : t.TextDim);
		ui.Spacer(UI::Size::Fixed(2.0f), UI::Size::Fixed(1.0f));
	}
	ui.EndBox();

	UI::DragPayload dropped;
	if (ui.AcceptDrop("##row", "asset", &dropped))
	{
		PlaceAssetsIn(dropped.Data, entity);   // models / prefabs become its children
		m_CollapsedEntities.erase(uuid);
	}
	else if (ui.AcceptDrop("##row", "entity", &dropped))
	{
		Entity child = m_Scene.FindEntityByUUID(std::strtoull(dropped.Data.c_str(), nullptr, 10));
		bool moved = false;
		if (child && zone == DropZone::Before)
		{
			moved = m_Scene.MoveEntity(child, entity.GetParent(), entity);
		}
		else if (child && zone == DropZone::After)
		{
			moved = afterAsFirstChild ? m_Scene.MoveEntity(child, entity, m_Scene.Wrap(entity.GetChildren().front()))
			                          : m_Scene.MoveEntity(child, entity.GetParent(), m_Scene.GetNextSibling(entity));
		}
		else if (child)
		{
			moved = m_Scene.MoveEntity(child, entity);   // last child; keeps its place in the world
			if (moved) m_CollapsedEntities.erase(uuid);   // show where it went
		}
		if (moved)
		{
			m_Selected = m_SelectionPrimary = child;
			m_SelectionSet = { child.GetUUID() };
		}
		else if (child)
		{
			m_SceneStatus = "An entity cannot go under itself or its children";
		}
	}
	ui.PopID();
}

void EditorLayer::HandleHierarchyBackground(UI::Context& ui, std::string_view boxId)
{
	// Dropped on the empty part of the panel: back to the scene root; assets are placed there.
	UI::DragPayload dropped;
	if (ui.AcceptDrop(boxId, "asset", &dropped))
	{
		PlaceAssetsIn(dropped.Data, {});
	}
	else if (ui.AcceptDrop(boxId, "entity", &dropped))
	{
		if (Entity child = m_Scene.FindEntityByUUID(std::strtoull(dropped.Data.c_str(), nullptr, 10)))
		{
			m_Scene.SetParent(child, {});
			m_Selected = child;
		}
	}

	// Right click on the empty part: the create menu.
	UI::Rect rect;
	if (Input::IsMouseButtonDown(MouseButton::Right) && !m_OpenEntityMenu && ui.GetBoxRect(boxId, rect) && rect.Contains(ui.GetMousePosition())
		&& !ui.IsPopupOpen("##entity_menu"))
	{
		ui.OpenPopup("##create_menu");
	}
}

void EditorLayer::DrawHierarchyMenus(UI::Context& ui)
{
	if (ui.BeginPopup("##entity_menu"))
	{
		const bool selected = static_cast<bool>(m_Selected);
		if (ui.MenuItem("Rename", "Double-click", selected, UI::Icon::Cursor)) BeginRename(m_Selected);
		if (ui.MenuItem("Duplicate", "Ctrl+D", selected)) DuplicateSelected();
		if (ui.MenuItem("Copy", "Ctrl+C", selected)) CopySelected();
		if (ui.MenuItem("Paste", "Ctrl+V", !m_EntityClipboard.empty())) PasteEntities();
		if (ui.MenuItem("Delete", "Del", selected, UI::Icon::Trash)) DeleteSelected();
		ui.MenuSeparator();
		if (ui.MenuItem("Focus", "F", selected, UI::Icon::Target)) FocusSelected();
		{
			const bool active = selected && m_Selected.GetComponent<TagComponent>().Active;
			if (ui.MenuItem(active ? "Deactivate" : "Activate", {}, selected))
			{
				for (Entity e : GetSelection()) e.GetComponent<TagComponent>().Active = !active;
			}
		}
		if (ui.MenuItem("Unparent", {}, selected && m_Selected.GetParent())) m_Scene.SetParent(m_Selected, {});
		{
			// Order among its siblings.
			const std::vector<Entity> siblings = selected ? m_Scene.GetSiblings(m_Selected) : std::vector<Entity>();
			const auto at = std::find(siblings.begin(), siblings.end(), m_Selected);
			const size_t index = static_cast<size_t>(at - siblings.begin());
			const bool found = at != siblings.end();
			if (ui.MenuItem("Move up", {}, found && index > 0)) m_Scene.MoveEntity(m_Selected, m_Selected.GetParent(), siblings[index - 1]);
			if (ui.MenuItem("Move down", {}, found && index + 1 < siblings.size()))
			{
				m_Scene.MoveEntity(m_Selected, m_Selected.GetParent(), index + 2 < siblings.size() ? siblings[index + 2] : Entity());
			}
		}
		if (ui.MenuItem("Save as prefab", {}, selected)) SavePrefab(m_Selected, "Prefabs://" + m_Selected.GetName() + ".tprefab");
		ui.MenuSeparator();
		if (ui.MenuItem("Add child: empty", {}, selected)) CreatePrimitive("Empty", m_Selected);
		if (ui.MenuItem("Add child: cube", {}, selected)) CreatePrimitive("Cube", m_Selected);
		if (ui.MenuItem("Add child: point light", {}, selected)) CreatePrimitive("Point Light", m_Selected);
		ui.EndPopup();
	}

	if (ui.BeginPopup("##create_menu"))
	{
		DrawCreateItems(ui);
		ui.MenuSeparator();
		if (ui.MenuItem("Paste", "Ctrl+V", !m_EntityClipboard.empty())) PasteEntities();
		ui.EndPopup();
	}
}

// ------------------------------------------------------------------------------------------------
// Commands
// ------------------------------------------------------------------------------------------------

void EditorLayer::BeginRename(Entity entity)
{
	if (!entity) return;
	m_Selected = entity;
	m_RenamingEntity = entity.GetUUID();
	m_RenameBuffer = entity.GetName();
	m_RenameFocusPending = true;
}

Entity EditorLayer::CreatePrimitive(const std::string& kind, Entity parent)
{
	// New objects appear where the camera looks (local to the parent when there is one).
	const glm::vec3 position = parent ? glm::vec3(0.0f) : (IsPlaying() ? glm::vec3(0.0f, 1.0f, 0.0f) : m_EditorCamera.Target);
	Entity e = m_Scene.CreateEntity(kind, parent);
	e.GetTransform().Position = position;

	if (kind == "Cube" || kind == "Sphere" || kind == "Plane" || kind == "Capsule" || kind == "Cylinder" || kind == "Cone")
	{
		std::string mesh = kind;
		std::transform(mesh.begin(), mesh.end(), mesh.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		e.AddComponent<MeshRendererComponent>().MeshAsset = m_Assets->GetMeshes().Get(mesh);
	}
	else if (kind == "Water") e.AddComponent<WaterComponent>();
	else if (kind == "Terrain")
	{
		e.GetTransform().Position = glm::vec3(0.0f);
		Terrain::EnsureHeights(e.AddComponent<TerrainComponent>());
		auto& renderer = e.AddComponent<MeshRendererComponent>();
		renderer.Color = { 0.36f, 0.52f, 0.28f, 1.0f };   // grass
		renderer.Roughness = 0.9f;
	}
	else if (kind == "Reflection Probe")
	{
		e.GetTransform().Position += glm::vec3(0.0f, parent ? 0.0f : 1.5f, 0.0f);
		e.AddComponent<ReflectionProbeComponent>();
	}
	else if (kind == "Directional Light")
	{
		e.GetTransform().Rotation = { glm::radians(-50.0f), glm::radians(30.0f), 0.0f };
		e.AddComponent<DirectionalLightComponent>();
	}
	else if (kind == "Point Light")
	{
		e.GetTransform().Position += glm::vec3(0.0f, parent ? 0.0f : 1.5f, 0.0f);
		e.AddComponent<PointLightComponent>();
	}
	else if (kind == "Spot Light")
	{
		e.GetTransform().Position += glm::vec3(0.0f, 3.0f, 0.0f);
		e.GetTransform().Rotation = { glm::radians(-90.0f), 0.0f, 0.0f };
		e.AddComponent<SpotLightComponent>();
	}
	else if (kind == "Camera")
	{
		e.AddComponent<CameraComponent>().Primary = false;   // don't steal the view
	}
	if (parent) m_CollapsedEntities.erase(parent.GetUUID());
	m_Selected = e;
	return e;
}

void EditorLayer::FocusSelected()
{
	if (!m_Selected) return;

	// The selection's world bounds (its mesh), or a small sphere around its origin.
	glm::vec3 center = m_Scene.GetWorldPosition(m_Selected);
	float radius = 1.0f;
	if (auto* renderer = m_Selected.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
	{
		const glm::mat4 world = m_Scene.GetWorldMatrix(m_Selected);
		const glm::vec3 lo = renderer->MeshAsset->GetBoundsMin(), hi = renderer->MeshAsset->GetBoundsMax();
		const glm::vec3 a = glm::vec3(world * glm::vec4(lo, 1.0f)), b = glm::vec3(world * glm::vec4(hi, 1.0f));
		center = (a + b) * 0.5f;
		radius = std::max(glm::length(b - a) * 0.5f, 0.25f);
	}
	m_EditorCamera.Focus(center, radius);
}

void EditorLayer::CopySelected()
{
	const std::vector<Entity> selection = GetSelection();
	if (selection.empty()) return;

	// Each selected tree (without the ones under another selected entity) with where it was.
	SceneSerializer::Json items = SceneSerializer::Json::array();
	for (const Entity& entity : selection)
	{
		bool underSelected = false;
		for (Entity p = entity.GetParent(); p; p = p.GetParent()) underSelected |= IsSelected(p);
		if (underSelected) continue;
		const glm::vec3 position = entity.GetTransform().Position;
		items.push_back({
			{ "prefab", Prefab::Save(m_Scene, entity, GetSerializerContext()) },
			{ "position", { position.x, position.y, position.z } },
			{ "parent", entity.GetParent() ? std::to_string(entity.GetParent().GetUUID()) : std::string() },
		});
	}
	m_EntityClipboard = items.dump();
	m_PasteOffset = 0.0f;
	m_SceneStatus = "Copied " + std::to_string(items.size()) + (items.size() == 1 ? " entity" : " entities");
}

void EditorLayer::PasteEntities()
{
	if (m_EntityClipboard.empty()) return;
	try
	{
		const SceneSerializer::Json items = SceneSerializer::Json::parse(m_EntityClipboard);
		m_PasteOffset += 1.0f;   // each paste a step further, next to the originals
		std::vector<uint64> pasted;
		Entity first;
		for (const auto& item : items)
		{
			const auto& p = item["position"];
			const glm::vec3 position = glm::vec3(p[0].get<float>(), p[1].get<float>(), p[2].get<float>()) + glm::vec3(m_PasteOffset, 0.0f, 0.0f);
			const std::string parentId = item.value("parent", std::string());
			Entity parent = parentId.empty() ? Entity() : m_Scene.FindEntityByUUID(std::strtoull(parentId.c_str(), nullptr, 10));
			if (Entity copy = Prefab::Instantiate(m_Scene, item["prefab"], GetSerializerContext(), position, parent))
			{
				pasted.push_back(copy.GetUUID());
				if (!first) first = copy;
			}
		}
		if (first)
		{
			m_Selected = m_SelectionPrimary = first;
			m_SelectionSet = pasted;
		}
	}
	catch (const std::exception&)
	{
		m_EntityClipboard.clear();
	}
}

void EditorLayer::PlaceAssetsIn(const std::string& paths, Entity parent)
{
	std::vector<uint64> placed;
	Entity first;
	size_t start = 0;
	while (start <= paths.size())
	{
		size_t end = paths.find('\n', start);
		if (end == std::string::npos) end = paths.size();
		const std::string path = paths.substr(start, end - start);
		start = end + 1;
		if (path.empty()) continue;

		// Side by side when several are dropped together.
		const glm::vec3 offset(1.5f * static_cast<float>(placed.size()), 0.0f, 0.0f);
		const glm::vec3 position = (parent ? glm::vec3(0.0f) : (IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target)) + offset;
		Entity root;
		if (AssetManager::IsModelFile(path))
		{
			if (Ref<Model> model = m_Assets->LoadModel(path))
			{
				root = InstantiateModel(m_Scene, *model, parent);
				root.GetTransform().Position = position;
			}
		}
		else if (path.size() > 8 && path.compare(path.size() - 8, 8, ".tprefab") == 0)
		{
			root = m_Prefabs.Instantiate(m_Scene, path, position, parent);
		}
		else if (path.size() > 4 && (path.compare(path.size() - 4, 4, ".wav") == 0 || path.compare(path.size() - 4, 4, ".ogg") == 0))
		{
			root = CreateAudioSource(path, position, parent);
		}
		if (root)
		{
			placed.push_back(root.GetUUID());
			if (!first) first = root;
		}
	}
	if (!first)
	{
		m_SceneStatus = "Only models and prefabs go into the hierarchy";
		return;
	}
	m_Selected = m_SelectionPrimary = first;
	m_SelectionSet = placed;
	m_SceneStatus = parent ? "Placed under " + parent.GetName() : "Placed in the scene";
}

void EditorLayer::FrameAll()
{
	glm::vec3 lo(std::numeric_limits<float>::max()), hi(std::numeric_limits<float>::lowest());
	bool any = false;
	for (auto [handle, renderer] : m_Scene.View<MeshRendererComponent>().each())
	{
		Entity entity = m_Scene.Wrap(handle);
		if (!renderer.MeshAsset || !m_Scene.IsActive(entity)) continue;
		const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
		glm::vec3 a(std::numeric_limits<float>::max()), b(std::numeric_limits<float>::lowest());
		for (int c = 0; c < 8; ++c)
		{
			const glm::vec3 l = renderer.MeshAsset->GetBoundsMin(), h = renderer.MeshAsset->GetBoundsMax();
			const glm::vec3 p = glm::vec3(world * glm::vec4((c & 1) ? h.x : l.x, (c & 2) ? h.y : l.y, (c & 4) ? h.z : l.z, 1.0f));
			a = glm::min(a, p);
			b = glm::max(b, p);
		}
		const glm::vec3 size = b - a;
		if (std::max(size.x, size.z) > 12.0f && size.y < 0.5f) continue;   // a ground: frame what stands on it
		lo = glm::min(lo, a);
		hi = glm::max(hi, b);
		any = true;
	}
	if (!any) return;
	m_EditorCamera.Focus((lo + hi) * 0.5f, std::max(glm::length(hi - lo) * 0.5f, 0.5f));
}

void EditorLayer::DropToFloor()
{
	// Unreal's End key: each selected entity (not the children of another selected one) moves
	// down until its lowest point touches what is under it, or the ground plane y = 0.
	int dropped = 0;
	for (Entity entity : GetSelection())
	{
		bool parentSelected = false;
		for (Entity p = entity.GetParent(); p; p = p.GetParent()) parentSelected |= IsSelected(p);
		if (parentSelected) continue;

		// Lowest point and centre of the entity in the world.
		const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
		glm::vec3 lo = glm::vec3(world[3]), hi = lo;
		if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
		{
			const glm::vec3 a = renderer->MeshAsset->GetBoundsMin(), b = renderer->MeshAsset->GetBoundsMax();
			lo = glm::vec3(std::numeric_limits<float>::max());
			hi = glm::vec3(std::numeric_limits<float>::lowest());
			for (int c = 0; c < 8; ++c)
			{
				const glm::vec3 p = glm::vec3(world * glm::vec4((c & 1) ? b.x : a.x, (c & 2) ? b.y : a.y, (c & 4) ? b.z : a.z, 1.0f));
				lo = glm::min(lo, p);
				hi = glm::max(hi, p);
			}
		}

		// A ray straight down from just under it (so it does not hit itself).
		const glm::vec3 start((lo.x + hi.x) * 0.5f, lo.y - 1e-3f, (lo.z + hi.z) * 0.5f);
		float floor = 0.0f;
		const PickResult hit = PickEntity(m_Scene, { start, { 0.0f, -1.0f, 0.0f } });
		if (hit.Hit) floor = hit.Point.y;
		else if (lo.y < 0.0f) continue;   // already below the ground plane and nothing under it

		const float dy = floor - lo.y;
		if (std::abs(dy) < 1e-5f) continue;
		// The world move, in the parent's space.
		glm::vec3 delta(0.0f, dy, 0.0f);
		if (Entity parent = entity.GetParent()) delta = glm::vec3(glm::inverse(m_Scene.GetWorldMatrix(parent)) * glm::vec4(delta, 0.0f));
		entity.GetTransform().Position += delta;
		++dropped;
	}
	if (dropped > 0) m_SceneStatus = "Dropped " + std::to_string(dropped) + (dropped == 1 ? " entity" : " entities") + " to the floor";
}

// ------------------------------------------------------------------------------------------------
// Prefab instances
// ------------------------------------------------------------------------------------------------

Entity EditorLayer::PrefabRootOf(Entity entity) const
{
	for (Entity e = entity; e; e = e.GetParent())
	{
		if (e.HasComponent<PrefabInstanceComponent>()) return e;
	}
	return {};
}

bool EditorLayer::ApplyPrefab(Entity root)
{
	if (!root || !root.HasComponent<PrefabInstanceComponent>()) return false;
	const std::string path = root.GetComponent<PrefabInstanceComponent>().Path;

	// The other copies' own changes against the prefab as it was, kept through the update.
	SceneSerializer::Json before;
	Prefab::LoadFile(path, before);
	std::vector<std::pair<Entity, std::vector<PrefabOverride>>> others;
	for (Entity instance : PrefabLibrary::FindInstances(m_Scene, path))
	{
		if (instance != root) others.push_back({ instance, PrefabOverrides::Diff(before, m_Scene, instance, GetSerializerContext()) });
	}

	if (!SavePrefab(root, path)) return false;
	m_PrefabData.erase(path);
	int updated = 0, kept = 0;
	for (auto& [instance, overrides] : others)
	{
		if (Entity copy = RevertPrefab(instance))
		{
			++updated;
			kept += PrefabOverrides::Apply(m_Scene, copy, overrides, GetSerializerContext());
		}
	}
	m_SceneStatus = "Applied to " + path + (updated > 0 ? " (" + std::to_string(updated) + " other cop" + (updated > 1 ? "ies" : "y") + " updated" +
		(kept > 0 ? ", " + std::to_string(kept) + " override" + (kept > 1 ? "s" : "") + " kept" : std::string()) + ")" : "");
	return true;
}

const SceneSerializer::Json* EditorLayer::GetPrefabData(const std::string& path)
{
	auto it = m_PrefabData.find(path);
	if (it == m_PrefabData.end())
	{
		SceneSerializer::Json data;
		if (!Prefab::LoadFile(path, data)) data = SceneSerializer::Json();
		it = m_PrefabData.emplace(path, std::move(data)).first;
	}
	return it->second.is_object() ? &it->second : nullptr;
}

Entity EditorLayer::RevertPrefab(Entity root)
{
	if (!root || !root.HasComponent<PrefabInstanceComponent>()) return {};
	const std::string path = root.GetComponent<PrefabInstanceComponent>().Path;

	// Same parent, same place, same name; the content comes from the prefab again.
	const Entity parent = root.GetParent();
	const TransformComponent transform = root.GetTransform();
	const std::string name = root.GetName();
	const bool wasSelected = IsSelected(root);
	Entity copy = m_Prefabs.Instantiate(m_Scene, path, transform.Position, parent);
	if (!copy)
	{
		m_SceneStatus = "Cannot revert: " + path + " cannot be loaded";
		return {};
	}
	copy.GetTransform().Rotation = transform.Rotation;
	copy.GetTransform().Scale = transform.Scale;
	copy.GetComponent<TagComponent>().Name = name;
	m_Scene.DestroyEntity(root);   // at the end of the frame
	if (wasSelected)
	{
		m_Selected = m_SelectionPrimary = copy;
		m_SelectionSet = { copy.GetUUID() };
	}
	return copy;
}

int EditorLayer::UpdatePrefabInstances(const std::string& path, Entity except)
{
	int updated = 0;
	for (Entity instance : PrefabLibrary::FindInstances(m_Scene, path))
	{
		if (instance == except) continue;
		if (RevertPrefab(instance)) ++updated;
	}
	return updated;
}
