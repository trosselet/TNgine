// The Animator window: the states of the selected animator as a graph, and what leads from one to
// the next (AnimatorComponent::States, Transitions), like Unity's.
//
// Drag a state to move it, the background to look around. Right-click a state to start a transition
// from it, then click the state it leads to. The selection's settings are under the graph.

#include "EditorLayer.h"

#include <algorithm>
#include <cmath>
#include <format>

#include <Scene/ModelAnimator.h>

using namespace TNgine;

namespace
{
	constexpr float kStateWidth = 150.0f, kStateHeight = 40.0f, kGraphHeight = 400.0f;

	const char* kTests[] = { ">", "<", "is on", "is off", "triggered" };

	std::string FreeName(const AnimatorComponent& animator, const std::string& wanted)
	{
		auto taken = [&](const std::string& name) { return std::any_of(animator.States.begin(), animator.States.end(), [&](const AnimatorState& s) { return s.Name == name; }); };
		if (!taken(wanted)) return wanted;
		for (int i = 2;; ++i) if (const std::string name = wanted + " " + std::to_string(i); !taken(name)) return name;
	}
}

void EditorLayer::DrawAnimatorWindow(UI::Context& ui)
{
	if (!m_ShowAnimator) return;
	if (m_Selected && m_Selected.HasComponent<AnimatorComponent>() && m_Selected.GetUUID() != m_AnimatorEntity)
	{
		m_AnimatorEntity = m_Selected.GetUUID();
		m_GraphState = m_GraphTransition = m_GraphLink = -1;
		m_GraphPan = glm::vec2(0.0f);
	}

	UI::WindowOptions options;
	options.Position = { 320.0f, 110.0f };
	options.Width = 860.0f;
	options.MaxHeight = 760.0f;
	if (!ui.BeginWindow("Animator", &m_ShowAnimator, options)) return;

	Entity entity = m_Scene.FindEntityByUUID(m_AnimatorEntity);
	auto* found = entity ? entity.TryGetComponent<AnimatorComponent>() : nullptr;
	if (!found)
	{
		ui.LabelDim("Select an entity with an Animator (the root of an animated model)");
		ui.EndWindow();
		return;
	}
	AnimatorComponent& animator = *found;
	const UI::Theme& theme = ui.GetTheme();
	const int stateCount = static_cast<int>(animator.States.size());
	if (m_GraphState != kAnyState && m_GraphState >= stateCount) m_GraphState = -1;
	if (m_GraphTransition >= static_cast<int>(animator.Transitions.size())) m_GraphTransition = -1;
	if (m_GraphLink != kAnyState && m_GraphLink >= stateCount) m_GraphLink = -1;

	auto indexOf = [&](const std::string& name) -> int
	{
		for (int i = 0; i < stateCount; ++i) if (animator.States[static_cast<size_t>(i)].Name == name) return i;
		return -1;
	};
	auto addState = [&](const std::string& name, const std::string& motion, glm::vec2 position)
	{
		AnimatorState state;
		state.Name = FreeName(animator, name);
		state.Motion = motion;
		state.Position = position;
		animator.States.push_back(std::move(state));
		m_GraphState = static_cast<int>(animator.States.size()) - 1;
		m_GraphTransition = -1;
	};
	auto removeState = [&](int index)
	{
		const std::string name = animator.States[static_cast<size_t>(index)].Name;
		std::erase_if(animator.Transitions, [&](const AnimatorTransition& t) { return t.From == name || t.To == name; });
		if (animator.EntryState == name) animator.EntryState.clear();
		animator.States.erase(animator.States.begin() + index);
		m_GraphState = m_GraphTransition = m_GraphLink = -1;
	};

	// ---- Header ----
	ui.BeginRow();
	ui.Label(entity.GetName());
	ui.LabelDim(m_GraphLink >= 0 ? "Click the state it leads to (Escape or the background: never mind)"
		: animator.States.empty() ? "Add the first state" : "Right-click a state for a transition, the background for a state");
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	if (ui.Button("State###add_state", { .Height = 24.0f, .Icon = UI::Icon::Plus })) ui.OpenPopup("##new_state");
	ui.SetTooltip("A state for one of the model's clips or blend trees");
	ui.EndRow();

	// ---- The graph ----
	UI::Rect canvas;
	const bool seen = ui.GetBoxRect("##graph", canvas);
	const glm::vec2 middle = seen ? glm::vec2(canvas.W, canvas.H) * 0.5f : glm::vec2(400.0f, kGraphHeight * 0.5f);
	const glm::vec2 mouse(ui.GetMousePosition().X, ui.GetMousePosition().Y);
	const glm::vec2 moved = mouse - m_GraphMouse;
	m_GraphMouse = mouse;
	auto toCanvas = [&](const glm::vec2& p) { return p + m_GraphPan + middle; };
	const glm::vec2 local = seen ? mouse - glm::vec2(canvas.X, canvas.Y) : middle;
	auto centerOf = [&](int index) { return toCanvas(index == kAnyState ? animator.AnyStatePosition : animator.States[static_cast<size_t>(index)].Position); };

	UI::BoxStyle style;
	style.Width = UI::Size::Grow();
	style.Height = UI::Size::Fixed(kGraphHeight);
	style.Background = UI::Color::Hex(0x0E1116);
	style.BorderColor = theme.WidgetBorder;
	style.BorderWidth = 1.0f;
	style.Radius = theme.WidgetRadius;
	style.ClipChildren = true;
	const UI::Interaction background = ui.BeginButtonBox("##graph", style);
	const bool backgroundMenu = ui.IsLastItemRightClicked();
	if (background.Held && !background.Pressed) m_GraphPan += moved;
	if (background.Pressed) { m_GraphState = m_GraphTransition = m_GraphLink = -1; }

	// Grid.
	const UI::Color gridColor = UI::Color::Hex(0x171C24);
	const glm::vec2 size = middle * 2.0f;
	for (float x = std::fmod(m_GraphPan.x + middle.x, 40.0f); x < size.x; x += 40.0f) ui.Line({ x, 0.0f }, { x, size.y }, 1.0f, gridColor);
	for (float y = std::fmod(m_GraphPan.y + middle.y, 40.0f); y < size.y; y += 40.0f) ui.Line({ 0.0f, y }, { size.x, y }, 1.0f, gridColor);

	// Where a line from a state's middle leaves its box.
	auto edgeOf = [](const glm::vec2& center, const glm::vec2& towards)
	{
		const glm::vec2 d = towards - center;
		const float tx = std::abs(d.x) > 1e-3f ? (kStateWidth * 0.5f + 3.0f) / std::abs(d.x) : 1e9f;
		const float ty = std::abs(d.y) > 1e-3f ? (kStateHeight * 0.5f + 3.0f) / std::abs(d.y) : 1e9f;
		return center + d * std::min({ tx, ty, 1.0f });
	};
	auto arrow = [&](const glm::vec2& a, const glm::vec2& b, const UI::Color& color, float width)
	{
		ui.Line({ a.x, a.y }, { b.x, b.y }, width, color);
		const glm::vec2 d = b - a;
		const float length = glm::length(d);
		if (length < 1.0f) return;
		const glm::vec2 along = d / length, side(-along.y, along.x), tip = b;
		for (float s : { 1.0f, -1.0f })
		{
			const glm::vec2 wing = tip - along * 10.0f + side * (5.5f * s);
			ui.Line({ tip.x, tip.y }, { wing.x, wing.y }, width, color);
		}
	};

	// Transitions: those between the same two states share one arrow, with how many they are on it.
	struct Handle { glm::vec2 At; int Transition; int Count; bool Selected; };
	std::vector<Handle> handles;
	for (size_t t = 0; t < animator.Transitions.size(); ++t)
	{
		const AnimatorTransition& transition = animator.Transitions[t];
		const int from = transition.From.empty() ? kAnyState : indexOf(transition.From), to = indexOf(transition.To);
		if (from < 0 || to < 0) continue;
		int count = 0;
		bool first = true, selected = false, back = false;
		for (size_t other = 0; other < animator.Transitions.size(); ++other)
		{
			const AnimatorTransition& o = animator.Transitions[other];
			if (o.From == transition.From && o.To == transition.To)
			{
				++count;
				first = first && other >= t;
				selected = selected || static_cast<int>(other) == m_GraphTransition;
			}
			back = back || (o.From == transition.To && o.To == transition.From && !transition.From.empty());
		}
		if (!first) continue;
		// One of each direction: side by side.
		glm::vec2 a = centerOf(from), b = centerOf(to);
		const glm::vec2 d = b - a;
		const float length = glm::length(d);
		if (back && length > 1.0f)
		{
			const glm::vec2 aside = glm::vec2(-d.y, d.x) / length * 9.0f;
			a += aside;
			b += aside;
		}
		const glm::vec2 start = edgeOf(a, b), end = edgeOf(b, a);
		const bool live = IsPlaying() && !animator.State.empty() && animator.State == transition.To && (!animator.FadeFrom.empty() || !animator.FadePose.empty());
		const UI::Color color = selected ? theme.Accent : live ? UI::Color::Hex(0x5CD6A9) : UI::Color::Hex(0x9AA4B5);
		arrow(start, end, color, selected || live ? 2.6f : 1.8f);
		handles.push_back({ (start + end) * 0.5f, selected ? m_GraphTransition : static_cast<int>(t), count, selected });
	}
	if (m_GraphLink >= 0) arrow(edgeOf(centerOf(m_GraphLink), local), local, theme.Accent, 2.0f);

	for (size_t h = 0; h < handles.size(); ++h)
	{
		const Handle& handle = handles[h];
		UI::BoxStyle dot;
		dot.Floating = true;
		dot.Offset = { handle.At.x - 9.0f, handle.At.y - 9.0f };
		dot.Width = dot.Height = UI::Size::Fixed(18.0f);
		dot.Radius = 9.0f;
		dot.BorderWidth = 1.5f;
		dot.CrossAlign = UI::Align::Center;
		dot.MainJustify = UI::Justify::Center;
		const std::string id = "##transition" + std::to_string(h);
		dot.Background = ui.PeekInteraction(id).Hovered ? UI::Color::Hex(0x2B3443) : UI::Color::Hex(0x1A2029);
		dot.BorderColor = handle.Selected ? theme.Accent : UI::Color::Hex(0x9AA4B5);
		if (ui.BeginButtonBox(id, dot).Clicked)
		{
			m_GraphTransition = handle.Transition;
			m_GraphState = m_GraphLink = -1;
		}
		if (handle.Count > 1) ui.Text(std::to_string(handle.Count), 11.0f, theme.Text);
		ui.EndBox();
	}

	// States, and "any state".
	const std::string entry = indexOf(animator.EntryState) >= 0 ? animator.EntryState : stateCount ? animator.States.front().Name : std::string();
	int openMenu = -1;
	auto stateBox = [&](int index)
	{
		const bool any = index == kAnyState;
		const std::string id = "##state" + std::to_string(index);
		const std::string name = any ? std::string("Any state") : animator.States[static_cast<size_t>(index)].Name;
		const std::string motion = any ? std::string() : animator.States[static_cast<size_t>(index)].Motion;
		const bool current = IsPlaying() && !any && !animator.State.empty() && animator.State == name;
		const glm::vec2 center = centerOf(index);
		UI::BoxStyle box;
		box.Floating = true;
		box.Offset = { center.x - kStateWidth * 0.5f, center.y - kStateHeight * 0.5f };
		box.Width = UI::Size::Fixed(kStateWidth);
		box.Height = UI::Size::Fixed(kStateHeight);
		box.Radius = 7.0f;
		box.CrossAlign = UI::Align::Center;
		box.MainJustify = UI::Justify::Center;
		box.ClipChildren = true;
		UI::Color fill = any ? UI::Color::Hex(0x24504A) : name == entry ? UI::Color::Hex(0x8A5320) : UI::Color::Hex(0x2A313D);
		if (current) fill = UI::Color::Hex(0x2E6FB7);
		const bool hovered = ui.PeekInteraction(id).Hovered;
		box.Background = fill;
		box.BorderWidth = m_GraphState == index ? 2.0f : 1.0f;
		box.BorderColor = m_GraphState == index ? theme.Accent : hovered ? UI::Color::Hex(0xC3CBD8) : UI::Color::Hex(0x566072);
		const UI::Interaction on = ui.BeginButtonBox(id, box);
		const bool menu = ui.IsLastItemRightClicked();
		ui.Text(name, 14.0f, theme.Text);
		if (!any) ui.Text(motion.empty() ? "no motion" : motion, 11.0f, theme.TextDim);
		if (current && animator.Length > 0.0f)
		{
			// How far through its motion it is.
			UI::BoxStyle bar;
			bar.Floating = true;
			bar.Offset = { 0.0f, kStateHeight - 3.0f };
			bar.Width = UI::Size::Fixed(kStateWidth * std::clamp(animator.Time / animator.Length, 0.0f, 1.0f));
			bar.Height = UI::Size::Fixed(3.0f);
			bar.Background = UI::Color::Hex(0xBFE0FF);
			ui.BeginBox("##progress", bar);
			ui.EndBox();
		}
		ui.EndBox();

		if (on.Pressed)
		{
			if (m_GraphLink >= 0)
			{
				const int from = m_GraphLink;
				m_GraphLink = -1;
				if (!any && from != index)
				{
					AnimatorTransition transition;
					transition.From = from == kAnyState ? std::string() : animator.States[static_cast<size_t>(from)].Name;
					transition.To = name;
					animator.Transitions.push_back(std::move(transition));
					m_GraphTransition = static_cast<int>(animator.Transitions.size()) - 1;
					m_GraphState = -1;
				}
				return;
			}
			m_GraphState = index;
			m_GraphTransition = -1;
		}
		else if (on.Held && m_GraphState == index)
		{
			(any ? animator.AnyStatePosition : animator.States[static_cast<size_t>(index)].Position) += moved;
		}
		if (menu) openMenu = index;
	};
	if (stateCount > 0) stateBox(kAnyState);
	for (int i = 0; i < stateCount; ++i) stateBox(i);
	ui.EndBox();
	if (Input::IsKeyDown(Key::Escape)) m_GraphLink = -1;

	// ---- Menus ----
	if (openMenu >= 0)
	{
		m_GraphMenu = openMenu;
		ui.OpenPopup("##state_menu");
	}
	else if (backgroundMenu) ui.OpenPopup("##new_state");
	if (ui.BeginPopup("##state_menu"))
	{
		if (ui.MenuItem("New transition")) { m_GraphLink = m_GraphMenu; ui.CloseCurrentPopup(); }
		if (m_GraphMenu != kAnyState && m_GraphMenu < static_cast<int>(animator.States.size()))
		{
			const std::string name = animator.States[static_cast<size_t>(m_GraphMenu)].Name;
			if (ui.MenuItem("Start here")) { animator.EntryState = name; ui.CloseCurrentPopup(); }
			if (IsPlaying() && ui.MenuItem("Go there now")) { animator.GoTo(name); ui.CloseCurrentPopup(); }
			ui.MenuSeparator();
			if (ui.MenuItem("Delete")) { removeState(m_GraphMenu); ui.CloseCurrentPopup(); }
		}
		ui.EndPopup();
	}
	if (ui.BeginPopup("##new_state"))
	{
		// A row of new states does not pile up on one spot.
		const glm::vec2 at = -m_GraphPan + glm::vec2(static_cast<float>(stateCount % 4) * 24.0f, static_cast<float>(stateCount % 6) * 20.0f);
		for (const AnimatorBlendTree& tree : animator.BlendTrees)
		{
			if (!tree.Name.empty() && ui.MenuItem(tree.Name + "  (blend)")) { addState(tree.Name, tree.Name, at); ui.CloseCurrentPopup(); }
		}
		if (animator.Clips)
		{
			for (const ModelAnimation& clip : *animator.Clips)
			{
				if (ui.MenuItem(clip.Name)) { addState(clip.Name, clip.Name, at); ui.CloseCurrentPopup(); }
			}
		}
		if (ui.MenuItem("Empty")) { addState("State", "", at); ui.CloseCurrentPopup(); }
		ui.EndPopup();
	}

	// A drop-down of choices.
	auto choice = [&](const char* label, const std::string& id, const std::string& current, const std::vector<std::string>& values, UI::Size width, auto&& choose)
	{
		if (label[0])
		{
			ui.BeginRow();
			ui.LabelDim(label);
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		}
		if (ui.Button((current.empty() ? std::string("None") : current) + "###" + id, { .Width = width, .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##choose_" + id);
		if (label[0]) ui.EndRow();
		if (!ui.BeginPopup("##choose_" + id)) return;
		for (size_t i = 0; i < values.size(); ++i)
		{
			if (ui.MenuItem(values[i] + "###" + std::to_string(i))) { choose(i); ui.CloseCurrentPopup(); }
		}
		if (values.empty()) ui.LabelDim("Nothing to choose from");
		ui.EndPopup();
	};

	// Every parameter in use, and what kind of switch it is.
	std::vector<std::pair<std::string, AnimatorCondition::Test>> parameters;
	auto use = [&](const std::string& name, AnimatorCondition::Test kind)
	{
		if (!name.empty() && std::none_of(parameters.begin(), parameters.end(), [&](const auto& p) { return p.first == name; })) parameters.emplace_back(name, kind);
	};
	for (const AnimatorBlendTree& tree : animator.BlendTrees)
	{
		use(tree.ParameterX, AnimatorCondition::Test::Greater);
		use(tree.ParameterY, AnimatorCondition::Test::Greater);
	}
	for (const AnimatorTransition& transition : animator.Transitions) for (const AnimatorCondition& c : transition.Conditions) use(c.Parameter, c.Is);

	// ---- The selection ----
	ui.PushID("details");
	if (m_GraphTransition >= 0)
	{
		ui.PushID(m_GraphTransition);
		AnimatorTransition& transition = animator.Transitions[static_cast<size_t>(m_GraphTransition)];
		ui.BeginRow();
		ui.Label((transition.From.empty() ? std::string("Any state") : transition.From) + "  ->  " + transition.To);
		// The others between the same two.
		std::vector<int> same;
		for (size_t t = 0; t < animator.Transitions.size(); ++t) if (animator.Transitions[t].From == transition.From && animator.Transitions[t].To == transition.To) same.push_back(static_cast<int>(t));
		if (same.size() > 1)
		{
			for (size_t i = 0; i < same.size(); ++i)
			{
				if (ui.Button(std::to_string(i + 1) + "###same" + std::to_string(i), { .Width = UI::Size::Fixed(26.0f), .Primary = same[i] == m_GraphTransition, .Height = 22.0f })) m_GraphTransition = same[i];
			}
		}
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		const bool remove = ui.Button("Delete###delete_transition", { .Height = 22.0f });
		ui.EndRow();
		ui.DragFloat("Cross-fade (s)", transition.Duration, 0.01f, 0.0f, 10.0f);
		bool waits = transition.ExitTime >= 0.0f;
		if (ui.Checkbox("Wait for a point of the motion", waits)) transition.ExitTime = waits ? 0.9f : -1.0f;
		ui.SetTooltip("0: its start, 1: its end. A motion that loops comes back to it each time around");
		if (waits) ui.SliderFloat("At", transition.ExitTime, 0.0f, 1.0f);
		ui.LabelDim(transition.Conditions.empty() ? (waits ? "No condition: taken as soon as it gets there" : "Add a condition, or a point to wait for: nothing leads there yet") : "When all of these hold:");
		int removed = -1;
		for (size_t c = 0; c < transition.Conditions.size(); ++c)
		{
			AnimatorCondition& condition = transition.Conditions[c];
			ui.PushID(static_cast<int32>(c));
			ui.BeginRow();
			ui.InputText("###parameter", condition.Parameter, { .Placeholder = "Parameter", .Width = UI::Size::Fixed(200.0f), .MaxLength = 48 });
			choice("", "test", kTests[static_cast<size_t>(condition.Is)], { kTests[0], kTests[1], kTests[2], kTests[3], kTests[4] }, UI::Size::Fixed(120.0f), [&](size_t i) { condition.Is = static_cast<AnimatorCondition::Test>(i); });
			if (condition.Is == AnimatorCondition::Test::Greater || condition.Is == AnimatorCondition::Test::Less) ui.DragFloat("###value", condition.Value, 0.01f);
			else ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			if (ui.Button("###remove", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removed = static_cast<int>(c);
			ui.EndRow();
			ui.PopID();
		}
		if (removed >= 0) transition.Conditions.erase(transition.Conditions.begin() + removed);
		if (ui.Button("Condition###add_condition", { .Height = 24.0f, .Icon = UI::Icon::Plus }))
		{
			AnimatorCondition condition;
			if (!parameters.empty()) { condition.Parameter = parameters.front().first; condition.Is = parameters.front().second; }
			transition.Conditions.push_back(std::move(condition));
		}
		if (remove)
		{
			animator.Transitions.erase(animator.Transitions.begin() + m_GraphTransition);
			m_GraphTransition = -1;
		}
		ui.PopID();
	}
	else if (m_GraphState >= 0 && m_GraphState != kAnyState && m_GraphState < static_cast<int>(animator.States.size()))
	{
		AnimatorState& state = animator.States[static_cast<size_t>(m_GraphState)];
		ui.PushID(m_GraphState);
		std::string name = state.Name;
		if (ui.InputText("State", name, { .MaxLength = 48 }) && name != state.Name && !name.empty() && indexOf(name) < 0)
		{
			// What points at it follows.
			for (AnimatorTransition& transition : animator.Transitions)
			{
				if (transition.From == state.Name) transition.From = name;
				if (transition.To == state.Name) transition.To = name;
			}
			if (animator.EntryState == state.Name) animator.EntryState = name;
			if (animator.State == state.Name) animator.State = name;
			state.Name = name;
		}
		std::vector<std::string> motions;
		for (const AnimatorBlendTree& tree : animator.BlendTrees) if (!tree.Name.empty()) motions.push_back(tree.Name);
		if (animator.Clips) for (const ModelAnimation& clip : *animator.Clips) motions.push_back(clip.Name);
		choice("Plays", "motion", state.Motion.empty() || ModelAnimator::HasMotion(animator, state.Motion) ? state.Motion : state.Motion + " (missing)", motions, UI::Size::Fixed(220.0f), [&](size_t i) { state.Motion = motions[i]; });
		ui.DragFloat("Speed", state.Speed, 0.01f, -10.0f, 10.0f);
		ui.Checkbox("Loop", state.Loop);
		ui.BeginRow();
		if (ui.Button("New transition", { .Height = 24.0f })) m_GraphLink = m_GraphState;
		if (state.Name != entry && ui.Button("Start here", { .Height = 24.0f })) animator.EntryState = state.Name;
		if (IsPlaying() && ui.Button("Go there now", { .Height = 24.0f })) animator.GoTo(state.Name);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		const bool remove = ui.Button("Delete###delete_state", { .Height = 24.0f });
		ui.EndRow();
		ui.PopID();
		if (remove) removeState(m_GraphState);
	}
	else if (m_GraphState == kAnyState)
	{
		ui.LabelDim("Transitions from here are looked at first, whatever the state (hit, fall, die)");
		if (ui.Button("New transition", { .Height = 24.0f })) m_GraphLink = kAnyState;
	}
	ui.PopID();

	// ---- Parameters: their values now, to try the graph ----
	if (!parameters.empty())
	{
		ui.Separator();
		ui.LabelDim("Parameters (scripts: SetFloat, SetBool, SetTrigger)");
		ui.PushID("parameters");
		for (const auto& [name, kind] : parameters)
		{
			if (kind == AnimatorCondition::Test::Greater || kind == AnimatorCondition::Test::Less)
			{
				float value = animator.GetFloat(name);
				if (ui.DragFloat(name, value, 0.01f)) animator.SetFloat(name, value);
			}
			else if (kind == AnimatorCondition::Test::Trigger)
			{
				ui.BeginRow();
				ui.LabelDim(name);
				ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
				if (ui.Button((animator.GetBool(name) ? "Waiting###" : "Trigger###") + name, { .Primary = animator.GetBool(name), .Height = 22.0f })) animator.SetTrigger(name);
				ui.EndRow();
			}
			else
			{
				bool value = animator.GetBool(name);
				if (ui.Checkbox(name, value)) animator.SetBool(name, value);
			}
		}
		ui.PopID();
	}
	ui.EndWindow();
}
