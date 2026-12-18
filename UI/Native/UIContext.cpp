#include "UIContext.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include <Core/Utils/Utils.hpp>

using namespace TNgine;
using namespace TNgine::UI;

namespace
{
	constexpr uint64 kFnvOffset = 1469598103934665603ull;
	constexpr uint64 kFnvPrime = 1099511628211ull;

	uint64 HashBytes(const void* data, size_t size, uint64 seed)
	{
		uint64 hash = seed ^ kFnvOffset;
		const auto* bytes = static_cast<const unsigned char*>(data);
		for (size_t i = 0; i < size; ++i)
		{
			hash ^= bytes[i];
			hash *= kFnvPrime;
		}
		return hash ? hash : 1; // 0 means "no id"
	}

	float32 MainSize(const Size& size) { return size.Mode == SizeMode::Fixed ? size.Value : 0.0f; }

	// ---- UTF-8 editing helpers (offsets are byte offsets on code point boundaries) ----

	bool IsContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

	size_t NextOffset(const std::string& s, size_t i)
	{
		if (i >= s.size()) return s.size();
		++i;
		while (i < s.size() && IsContinuation(s[i])) ++i;
		return i;
	}

	size_t PrevOffset(const std::string& s, size_t i)
	{
		if (i == 0) return 0;
		--i;
		while (i > 0 && IsContinuation(s[i])) --i;
		return i;
	}

	bool IsWordChar(char c)
	{
		return c != ' ' && c != '\t' && c != '.' && c != ',' && c != ';' && c != ':' && c != '/' && c != '\\' && c != '-' && c != '_';
	}

	// Ctrl+Left: start of the previous word.
	size_t PrevWord(const std::string& s, size_t i)
	{
		while (i > 0 && !IsWordChar(s[PrevOffset(s, i)])) i = PrevOffset(s, i);
		while (i > 0 && IsWordChar(s[PrevOffset(s, i)])) i = PrevOffset(s, i);
		return i;
	}

	// Ctrl+Right: end of the next word.
	size_t NextWord(const std::string& s, size_t i)
	{
		while (i < s.size() && !IsWordChar(s[i])) i = NextOffset(s, i);
		while (i < s.size() && IsWordChar(s[i])) i = NextOffset(s, i);
		return i;
	}

	size_t CountCodepoints(std::string_view s)
	{
		size_t count = 0;
		for (char c : s)
		{
			if (!IsContinuation(c)) ++count;
		}
		return count;
	}

	void AppendUtf8(std::string& out, uint32 cp)
	{
		if (cp < 0x80)
		{
			out += static_cast<char>(cp);
		}
		else if (cp < 0x800)
		{
			out += static_cast<char>(0xC0 | (cp >> 6));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		}
		else if (cp < 0x10000)
		{
			out += static_cast<char>(0xE0 | (cp >> 12));
			out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		}
		else if (cp < 0x110000)
		{
			out += static_cast<char>(0xF0 | (cp >> 18));
			out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
			out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (cp & 0x3F));
		}
	}
}

Context::Context()
{
	m_IdStack.push_back(kFnvOffset);
}

// ------------------------------------------------------------------------------------------------
// IDs and state
// ------------------------------------------------------------------------------------------------

std::string_view Context::DisplayText(std::string_view label)
{
	// "Play##menu": displays "Play", hashes the whole string (ImGui convention).
	const size_t pos = label.find("##");
	return pos == std::string_view::npos ? label : label.substr(0, pos);
}

WidgetID Context::MakeID(std::string_view label) const
{
	// "Undo (3)###undo": only "###undo" is hashed, so the visible text can change (ImGui convention).
	if (const size_t pos = label.find("###"); pos != std::string_view::npos)
	{
		label = label.substr(pos);
	}
	return HashBytes(label.data(), label.size(), m_IdStack.back());
}

void Context::PushID(std::string_view id)
{
	m_IdStack.push_back(MakeID(id));
}

void Context::PushID(int32 id)
{
	m_IdStack.push_back(HashBytes(&id, sizeof(id), m_IdStack.back()));
}

void Context::PopID()
{
	if (m_IdStack.size() > 1)
	{
		m_IdStack.pop_back();
	}
}

Context::WidgetState& Context::State(WidgetID id)
{
	WidgetState& state = m_States[id];
	state.LastFrame = m_Frame;
	return state;
}

float32 Context::Animate(float32 current, float32 target) const
{
	const float32 t = 1.0f - std::exp(-m_Theme.AnimationSpeed * m_Input.DeltaTime);
	return current + (target - current) * t;
}

Interaction Context::Interact(WidgetID id, int32 node)
{
	m_Nodes[static_cast<size_t>(node)].Interactive = true;

	const bool down = m_Input.MouseDown[0];
	const bool pressed = down && !m_PrevMouseDown[0];
	const bool released = !down && m_PrevMouseDown[0];

	Interaction result;
	result.Hovered = m_HotId == id && (m_ActiveId == 0 || m_ActiveId == id);
	result.Pressed = result.Hovered && pressed;
	result.Held = m_ActiveId == id && down;
	result.Clicked = m_ActiveId == id && released && m_HotId == id;

	if (m_Navigation)
	{
		m_NavItems.push_back(id);
		if (m_NavShown && m_NavId == id) result.Hovered = true;   // (it looks as under the mouse)
		if (m_NavPressed == id) result.Pressed = result.Clicked = true;
	}

	m_LastItemHovered = result.Hovered;
	m_LastItemId = id;
	if (result.Hovered || result.Held) m_Cursor = CursorKind::Hand;   // widgets refine it after Interact()
	if (result.Hovered && m_HoverTrackId != id)
	{
		m_HoverTrackId = id;
		m_HoverStart = m_Time;
	}
	m_LastItemRightClicked = m_HotId == id && m_Input.MouseDown[1] && !m_PrevMouseDown[1];
	m_LastItemDoubleClicked = false;
	if (result.Clicked)
	{
		m_LastItemDoubleClicked = m_ItemClickId == id && m_Time - m_ItemClickTime < 0.35f;
		m_ItemClickId = m_LastItemDoubleClicked ? 0 : id;   // a third click starts over
		m_ItemClickTime = m_Time;
	}
	return result;
}

// ------------------------------------------------------------------------------------------------
// Frame
// ------------------------------------------------------------------------------------------------

void Context::BeginFrame(const FrameInput& input)
{
	const Vec2 previousMouse = m_Input.MousePosition;

	m_Input = input;
	++m_Frame;

	if (!m_Input.MouseAvailable)
	{
		m_Input.MousePosition = { -1e9f, -1e9f };
		m_Input.MouseDown[0] = m_Input.MouseDown[1] = m_Input.MouseDown[2] = false;
		m_Input.MouseWheel = 0.0f;
	}

	m_DragLast = m_Input.MousePosition - previousMouse;
	m_Cursor = CursorKind::Arrow;
	m_Tooltip.clear();
	m_NextMixedMask = 0;
	m_Time += m_Input.DeltaTime;
	m_PreviousTextField = 0;


	if (!m_Input.KeyboardAvailable)
	{
		m_FocusId = 0;
		m_Input.Keys.clear();
		m_Input.Characters.clear();
	}

	if (m_OpenPopup != 0 && m_Frame > m_PopupOpenedFrame + 1)
	{
		const bool pressed = (m_Input.MouseDown[0] && !m_PrevMouseDown[0]) || (m_Input.MouseDown[1] && !m_PrevMouseDown[1]);
		const bool escape = std::any_of(m_Input.Keys.begin(), m_Input.Keys.end(), [](const KeyEvent& k) { return k.Key == KeyCode::Escape; });
		if ((pressed && m_HoveredRootId != m_OpenPopup) || escape)
		{
			m_OpenPopup = 0;
		}
	}

	// Press: the hovered widget becomes active; clicking a window brings it to the front.
	if (m_Input.MouseDown[0] && !m_PrevMouseDown[0])
	{
		m_PressPosition = m_Input.MousePosition;
		// Clicking anywhere else drops the text focus (the field itself re-takes it).
		if (m_HotId != m_FocusId)
		{
			m_FocusId = 0;
		}

		m_ActiveId = m_HotId;
		if (m_HoveredRootId != 0)
		{
			State(m_HoveredRootId).Z = m_NextZ++;
		}
	}

	Navigate();

	if (m_Input.MouseWheel != 0.0f && m_ScrollTarget != 0)
	{
		WidgetState& state = State(m_ScrollTarget);
		state.Scroll = std::clamp(state.Scroll - m_Input.MouseWheel * 48.0f, 0.0f, state.MaxScroll);
	}

	m_Nodes.clear();
	m_Roots.clear();
	m_Stack.clear();
	m_TextArena.clear();
	m_IdStack.resize(1);

	// Full-screen root for HUD-style UI (lowest layer).
	BoxStyle screen;
	screen.Width = Size::Fixed(m_Input.DisplaySize.X);
	screen.Height = Size::Fixed(m_Input.DisplaySize.Y);
	screen.Dir = Direction::Column;
	m_ScreenRoot = OpenRoot(MakeID("##screen"), screen, 0);
}

void Context::Navigate()
{
	m_NavPressed = 0;
	if (!m_Navigation || m_FocusId != 0 || m_NavLast.empty()) return;   // (a text field has the keys)

	// The mouse moved: the frame goes away (it comes back with a key).
	if (m_NavShown && (std::abs(m_Input.MousePosition.X - m_NavMouse.X) > 2.0f || std::abs(m_Input.MousePosition.Y - m_NavMouse.Y) > 2.0f) && m_Input.MouseAvailable) m_NavShown = false;
	m_NavMouse = m_Input.MousePosition;

	enum Move { None, Next, Previous, Up, Down, Left, Right, Press, Leave };
	std::vector<Move> moves;
	std::vector<KeyEvent> kept;
	for (const KeyEvent& key : m_Input.Keys)
	{
		Move move = None;
		switch (key.Key)
		{
		case KeyCode::Tab: move = key.Shift ? Previous : Next; break;
		case KeyCode::Up: move = Up; break;
		case KeyCode::Down: move = Down; break;
		case KeyCode::Left: move = Left; break;
		case KeyCode::Right: move = Right; break;
		case KeyCode::Enter:
		case KeyCode::Space: move = m_NavShown ? Press : None; break;
		case KeyCode::Escape: move = m_NavShown ? Leave : None; break;
		default: break;
		}
		if (move == None) kept.push_back(key);
		else moves.push_back(move);
	}
	const Move pad[] = { Up, Down, Left, Right, Press, Leave };
	for (int b = 0; b < FrameInput::NavCount; ++b) if (m_Input.Navigation[b] && (m_NavShown || (pad[b] != Press && pad[b] != Leave))) moves.push_back(pad[b]);
	if (moves.empty()) return;
	m_Input.Keys = std::move(kept);   // (taken: the game does not get them too)

	auto index = [&]() -> int
	{
		for (size_t i = 0; i < m_NavLast.size(); ++i) if (m_NavLast[i].Id == m_NavId) return static_cast<int>(i);
		return -1;
	};
	for (Move move : moves)
	{
		const int at = index();
		if (move == Leave) { m_NavShown = false; continue; }
		if (move == Press) { if (at >= 0) m_NavPressed = m_NavId; continue; }
		if (at < 0 || !m_NavShown)
		{
			// The first move shows the frame, on the first widget (or the one it was on).
			m_NavId = m_NavLast[static_cast<size_t>(std::max(at, 0))].Id;
			m_NavShown = true;
			continue;
		}
		if (move == Next || move == Previous)
		{
			const int count = static_cast<int>(m_NavLast.size());
			m_NavId = m_NavLast[static_cast<size_t>((at + (move == Next ? 1 : count - 1)) % count)].Id;
			continue;
		}
		// The nearest widget that way: straight ahead counts more than aside.
		const Rect& from = m_NavLast[static_cast<size_t>(at)].Bounds;
		const Vec2 centre = { from.X + from.W * 0.5f, from.Y + from.H * 0.5f };
		const Vec2 way = move == Up ? Vec2{ 0.0f, -1.0f } : move == Down ? Vec2{ 0.0f, 1.0f } : move == Left ? Vec2{ -1.0f, 0.0f } : Vec2{ 1.0f, 0.0f };
		float32 best = 1e30f;
		for (const NavItem& item : m_NavLast)
		{
			if (item.Id == m_NavId) continue;
			const Vec2 to = { item.Bounds.X + item.Bounds.W * 0.5f - centre.X, item.Bounds.Y + item.Bounds.H * 0.5f - centre.Y };
			const float32 ahead = to.X * way.X + to.Y * way.Y;
			if (ahead <= 1.0f) continue;
			const float32 aside = std::abs(to.X * way.Y - to.Y * way.X);
			const float32 score = ahead + aside * 2.5f;
			if (score < best) { best = score; m_NavId = item.Id; }
		}
	}
}

void Context::EndFrame()
{
	if (m_Stack.size() != 1)
	{
		CLOG_WARN("[UI] unbalanced Begin/End calls ({} open)", m_Stack.size() - 1);
	}
	m_Stack.clear();

	// Tooltip: next to the cursor, kept on screen.
	if (!m_Tooltip.empty() && !m_Drag.Active && m_ActiveId == 0)
	{
		BoxStyle tip;
		tip.Pad = Padding::XY(10.0f, 6.0f);
		tip.Radius = m_Theme.WidgetRadius;
		tip.Background = Color::Hex(0x0B0D12, 0.96f);
		tip.BorderColor = m_Theme.WindowBorder;
		tip.BorderWidth = 1.0f;
		tip.DropShadow = m_Theme.WindowShadow;
		Vec2 position = m_Input.MousePosition + Vec2{ 14.0f, 20.0f };
		const WidgetID tipId = MakeID("##tooltip");
		if (auto it = m_States.find(tipId); it != m_States.end())
		{
			position.X = std::min(position.X, m_Input.DisplaySize.X - it->second.Bounds.W - 6.0f);
			position.Y = std::min(position.Y, m_Input.DisplaySize.Y - it->second.Bounds.H - 6.0f);
		}
		tip.Offset = position;
		tip.Dir = Direction::Column;
		tip.Gap = 2.0f;
		OpenRoot(tipId, tip, std::numeric_limits<int32>::max());
		// One text line per '\n': the first line reads as a title, the others dimmed.
		size_t start = 0;
		bool first = true;
		while (start <= m_Tooltip.size())
		{
			size_t end = m_Tooltip.find('\n', start);
			if (end == std::string::npos) end = m_Tooltip.size();
			AddText(std::string_view(m_Tooltip).substr(start, end - start), m_Theme.FontSize - 1.0f, first ? m_Theme.Text : m_Theme.TextDim);
			first = false;
			start = end + 1;
		}
		m_Stack.clear();
	}

	// Drag preview: the payload label next to the cursor, above everything.
	if (m_Drag.Active && !m_Drag.Payload.Label.empty())
	{
		BoxStyle tag;
		tag.Pad = Padding::XY(10.0f, 6.0f);
		tag.Radius = m_Theme.WidgetRadius;
		tag.Background = m_Theme.Accent.WithAlpha(0.92f);
		tag.DropShadow = m_Theme.WindowShadow;
		tag.Offset = m_Input.MousePosition + Vec2{ 14.0f, 10.0f };
		OpenRoot(0, tag, std::numeric_limits<int32>::max());
		AddText(m_Drag.Payload.Label, m_Theme.FontSize, m_Theme.AccentText);
		m_Stack.clear();
	}

	// The frame around the widget navigation is on (where it was last frame).
	if (m_Navigation && m_NavShown)
	{
		for (const NavItem& item : m_NavLast)
		{
			if (item.Id != m_NavId) continue;
			BoxStyle ring;
			ring.Offset = { item.Bounds.X - 3.0f, item.Bounds.Y - 3.0f };
			ring.Width = Size::Fixed(item.Bounds.W + 6.0f);
			ring.Height = Size::Fixed(item.Bounds.H + 6.0f);
			ring.Radius = m_Theme.WidgetRadius + 3.0f;
			ring.BorderColor = m_Theme.Accent;
			ring.BorderWidth = 2.0f;
			OpenRoot(0, ring, std::numeric_limits<int32>::max() - 3);
			m_Stack.clear();
			break;
		}
	}

	for (Root& root : m_Roots)
	{
		ResolveLayout(root.Node, m_Input.DisplaySize);
	}

	// Where the navigable widgets ended up, for the next frame's moves.
	m_NavLast.clear();
	for (WidgetID id : m_NavItems)
	{
		auto it = m_States.find(id);
		if (it != m_States.end() && it->second.Bounds.W > 0.0f) m_NavLast.push_back({ id, it->second.VisibleBounds.W > 0.0f ? it->second.VisibleBounds : it->second.Bounds });
	}
	m_NavItems.clear();
	m_NavPressed = 0;

	std::stable_sort(m_Roots.begin(), m_Roots.end(), [](const Root& a, const Root& b) { return a.Z < b.Z; });

	ResolveHover();

	m_DrawList.Reset(m_Input.Scale, m_Input.DisplaySize * m_Input.Scale);
	for (const Root& root : m_Roots)
	{
		Draw(root.Node);
	}

	if (!m_Input.MouseDown[0])
	{
		m_ActiveId = 0;
	}

	// Tab in the last field: nothing after it, forget the request.
	if (m_FocusNextAfter != 0 && m_Frame > m_FocusNextFrame)
	{
		m_FocusNextAfter = 0;
	}

	// The focused field was not submitted this frame (window closed, ...): drop the focus.
	if (m_FocusId != 0)
	{
		auto it = m_States.find(m_FocusId);
		if (it == m_States.end() || it->second.LastFrame != m_Frame)
		{
			m_FocusId = 0;
		}
	}

	std::copy(std::begin(m_Input.MouseDown), std::end(m_Input.MouseDown), std::begin(m_PrevMouseDown));

	// The drop happened this frame (targets saw it): the drag is over.
	if (!m_Input.MouseDown[0])
	{
		if (m_Drag.Active)
		{
			m_Unclaimed = m_Drag.Payload;   // no target took it
			m_UnclaimedFrame = m_Frame + 1;
			m_UnclaimedAt = m_Input.MousePosition;
		}
		m_Drag = {};
	}

	// Forget widgets that have not been seen for a while.
	if (m_Frame % 120 == 0)
	{
		// Windows stay: their position and size are the layout, even while they are closed.
		std::erase_if(m_States, [this](const auto& entry) { return !entry.second.IsWindow && entry.second.LastFrame + 600 < m_Frame; });
	}
}

// ------------------------------------------------------------------------------------------------
// Tree building
// ------------------------------------------------------------------------------------------------

int32 Context::OpenRoot(WidgetID id, const BoxStyle& style, int32 z)
{
	Node node;
	node.Id = id;
	node.Style = style;
	m_Nodes.push_back(node);

	const int32 index = static_cast<int32>(m_Nodes.size() - 1);
	m_Roots.push_back({ index, z });
	m_Stack.push_back(index);
	return index;
}

int32 Context::OpenNode(WidgetID id, const BoxStyle& style)
{
	const int32 index = AddLeaf(id, style);
	m_Stack.push_back(index);
	return index;
}

void Context::CloseNode()
{
	if (m_Stack.size() > 1)
	{
		m_Stack.pop_back();
	}
}

int32 Context::AddLeaf(WidgetID id, const BoxStyle& style)
{
	Node node;
	node.Id = id;
	node.Style = style;
	node.Parent = m_Stack.empty() ? -1 : m_Stack.back();
	m_Nodes.push_back(node);

	const int32 index = static_cast<int32>(m_Nodes.size() - 1);

	if (node.Parent >= 0)
	{
		Node& parent = m_Nodes[static_cast<size_t>(node.Parent)];
		if (parent.LastChild < 0)
		{
			parent.FirstChild = index;
		}
		else
		{
			m_Nodes[static_cast<size_t>(parent.LastChild)].Next = index;
		}
		parent.LastChild = index;
	}

	return index;
}

int32 Context::AddText(std::string_view text, float32 size, const Color& color, bool wrap)
{
	BoxStyle style;
	style.Width = wrap ? Size::Grow() : Size::Fit();

	const int32 index = AddLeaf(0, style);
	Node& node = m_Nodes[static_cast<size_t>(index)];
	node.Content = ContentType::Text;
	node.TextOffset = static_cast<uint32>(m_TextArena.size());
	node.TextLength = static_cast<uint32>(text.size());
	node.FontSize = size;
	node.TextColor = color;
	node.Wrap = wrap;
	m_TextArena.append(text);

	if (m_Font && !wrap)
	{
		const Vec2 measured = m_Font->MeasureText(text, size);
		node.TextW = measured.X;
		node.TextH = measured.Y;
	}
	else if (m_Font)
	{
		node.TextH = m_Font->GetLineHeight(size);
	}

	return index;
}

void Context::BeginBox(std::string_view id, const BoxStyle& style)
{
	OpenNode(id.empty() ? 0 : MakeID(id), style);
}

void Context::EndBox()
{
	CloseNode();
}

Interaction Context::PeekInteraction(std::string_view id) const
{
	const WidgetID wid = MakeID(id);
	Interaction result;
	result.Hovered = m_HotId == wid && (m_ActiveId == 0 || m_ActiveId == wid);
	result.Held = m_ActiveId == wid && m_Input.MouseDown[0];
	return result;
}

Interaction Context::BeginButtonBox(std::string_view id, const BoxStyle& style)
{
	const WidgetID wid = MakeID(id);
	const int32 node = OpenNode(wid, style);
	return Interact(wid, node);
}

void Context::BeginRow(float32 gap, Align crossAlign)
{
	BoxStyle style;
	style.Dir = Direction::Row;
	style.Width = Size::Grow();
	style.Gap = gap < 0.0f ? m_Theme.Spacing : gap;
	style.CrossAlign = crossAlign;
	OpenNode(0, style);
}

void Context::BeginColumn(float32 gap)
{
	BoxStyle style;
	style.Dir = Direction::Column;
	style.Width = Size::Grow();
	style.Gap = gap < 0.0f ? m_Theme.Spacing : gap;
	OpenNode(0, style);
}

// ------------------------------------------------------------------------------------------------
// Windows
// ------------------------------------------------------------------------------------------------

bool Context::BeginWindow(std::string_view title, bool* open, const WindowOptions& options)
{
	if (open && !*open)
	{
		return false;
	}

	const WidgetID id = MakeID(title);
	WidgetState& state = State(id);
	state.IsWindow = true;
	if (!state.Initialized)
	{
		state.Initialized = true;
		state.WindowPosition = options.Position;
		state.Z = m_NextZ++;
	}

	const Theme& t = m_Theme;
	const float32 width = state.WindowSize.X > 0.0f ? state.WindowSize.X : options.Width;

	// The display may have shrunk since the layout was saved: keep the title bar reachable.
	if (m_Input.DisplaySize.X > 0.0f && m_Input.DisplaySize.Y > 0.0f)
	{
		state.WindowPosition.X = std::clamp(state.WindowPosition.X, 40.0f - width, std::max(0.0f, m_Input.DisplaySize.X - 40.0f));
		state.WindowPosition.Y = std::clamp(state.WindowPosition.Y, 0.0f, std::max(0.0f, m_Input.DisplaySize.Y - t.TitleBarHeight));
	}

	BoxStyle window;
	window.Dir = Direction::Column;
	window.Width = Size::Fixed(width);
	window.Background = t.WindowBg;
	window.BorderColor = t.WindowBorder;
	window.BorderWidth = t.BorderWidth;
	window.Radius = t.WindowRadius;
	window.DropShadow = t.WindowShadow;
	window.Offset = state.WindowPosition;

	// Windows are independent roots (drawn above the screen layer, ordered by Z).
	m_Stack.push_back(m_ScreenRoot); // keep the stack non-empty for nesting checks
	const int32 rootNode = OpenRoot(id, window, state.Z);

	// ---- Title bar (drag handle) ----
	BoxStyle bar;
	bar.Dir = Direction::Row;
	bar.Width = Size::Grow();
	bar.Height = Size::Fixed(t.TitleBarHeight);
	bar.Pad = Padding::XY(t.WindowPadding, 0.0f);
	bar.CrossAlign = Align::Center;
	bar.Gap = t.Spacing;
	bar.Background = t.Backdrop;
	bar.Radius = t.WindowRadius;

	const WidgetID barId = HashBytes("##titlebar", 10, id);
	const int32 barNode = OpenNode(barId, bar);
	const Interaction drag = Interact(barId, barNode);
	if (drag.Hovered || drag.Held) m_Cursor = CursorKind::Arrow;   // title bars move, not click

	if (drag.Pressed)
	{
		state.DragRaw = state.WindowPosition;
	}
	if (m_ActiveId == barId && m_Input.MouseDown[0])
	{
		m_DraggedWindow.assign(title);
		m_WindowDragFrame = m_Frame;
	}
	else if (m_ActiveId == barId && m_PrevMouseDown[0])
	{
		m_DroppedWindow.assign(title);
		m_WindowDropFrame = m_Frame;
	}
	if (drag.Held && options.Movable)
	{
		// The unsnapped position follows the mouse exactly; the window shows it snapped,
		// so leaving a snap only takes moving the mouse past the threshold.
		state.DragRaw = state.DragRaw + m_DragLast;
		Vec2 position = state.DragRaw;

		if (t.WindowSnap > 0.0f && state.Bounds.W > 0.0f)
		{
			std::vector<float32> starts, ends;
			const Vec2 size = { state.Bounds.W, state.Bounds.H };
			for (int axis = 0; axis < 2; ++axis)
			{
				const bool vertical = axis == 1;
				CollectSnapEdges(id, vertical, starts, ends);
				float32& start = vertical ? position.Y : position.X;
				const float32 extent = vertical ? size.Y : size.X;
				const float32 byStart = SnapEdge(start, starts) - start;
				const float32 byEnd = SnapEdge(start + extent, ends) - (start + extent);
				// The smaller correction wins (both edges may be near something).
				if (byStart != 0.0f && (byEnd == 0.0f || std::abs(byStart) <= std::abs(byEnd))) start += byStart;
				else start += byEnd;
			}
		}

		// Keep the title bar reachable.
		position.X = std::clamp(position.X, 40.0f - width, m_Input.DisplaySize.X - 40.0f);
		position.Y = std::clamp(position.Y, 0.0f, std::max(0.0f, m_Input.DisplaySize.Y - t.TitleBarHeight));
		state.WindowPosition = position;
		m_Nodes[m_Roots.back().Node].Style.Offset = state.WindowPosition;
	}

	AddText(DisplayText(title), t.TitleSize, t.TitleText);
	Spacer(Size::Grow(), Size::Fixed(1.0f));

	if (open)
	{
		const WidgetID closeId = HashBytes("##close", 7, id);
		WidgetState& closeState = State(closeId);

		BoxStyle close;
		close.Width = Size::Fixed(22.0f);
		close.Height = Size::Fixed(20.0f);
		close.Radius = t.WidgetRadius;
		close.CrossAlign = Align::Center;
		close.MainJustify = Justify::Center;

		const int32 closeNode = OpenNode(closeId, close);
		const Interaction in = Interact(closeId, closeNode);
		closeState.HoverT = Animate(closeState.HoverT, in.Hovered ? 1.0f : 0.0f);
		m_Nodes[static_cast<size_t>(closeNode)].Style.Background = t.WidgetHover.WithAlpha(closeState.HoverT);
		AddIcon(UI::Icon::Close, 11.0f, Color::Lerp(t.TextDim, t.Text, closeState.HoverT));
		CloseNode();

		if (in.Clicked)
		{
			*open = false;
		}
	}

	CloseNode(); // title bar

	BoxStyle separator;
	separator.Width = Size::Grow();
	separator.Height = Size::Fixed(1.0f);
	separator.Background = t.Separator;
	AddLeaf(0, separator);

	// ---- Content ----
	BoxStyle content;
	content.Dir = Direction::Column;
	content.Width = Size::Grow();
	content.Pad = Padding::All(t.WindowPadding);
	content.Gap = t.Spacing;
	if (state.WindowSize.Y > 0.0f)
	{
		// Resized by the user: fixed height, the content scrolls.
		content.Height = Size::Fixed(std::max(0.0f, state.WindowSize.Y - t.TitleBarHeight - 1.0f));
		content.ScrollY = true;
	}
	else if (options.MaxHeight > 0.0f)
	{
		content.Height.Max = options.MaxHeight;
		content.ScrollY = true;
	}
	const int32 contentNode = OpenNode(HashBytes("##content", 9, id), content);

	m_WindowStack.push_back({ id, rootNode, contentNode, options.Width, options.Resizable });
	m_IdStack.push_back(id);
	return true;
}

void Context::EndWindow()
{
	PopID();
	CloseNode(); // content

	// ---- Resize grip (bottom-right corner), over the content ----
	if (!m_WindowStack.empty())
	{
		const OpenWindow window = m_WindowStack.back();
		m_WindowStack.pop_back();

		if (window.Resizable)
		{
			const Theme& t = m_Theme;
			WidgetState& state = State(window.Id);
			const WidgetID gripId = HashBytes("##resize", 8, window.Id);
			WidgetState& gripState = State(gripId);

			BoxStyle grip;
			grip.Floating = true;
			grip.Anchor = { 1.0f, 1.0f };
			grip.Pivot = { 1.0f, 1.0f };
			grip.Width = Size::Fixed(14.0f);
			grip.Height = Size::Fixed(14.0f);
			grip.Radius = t.WindowRadius * 0.5f;
			const int32 gripNode = AddLeaf(gripId, grip);
			const Interaction in = Interact(gripId, gripNode);
			if (in.Hovered || in.Held) m_Cursor = CursorKind::ResizeNWSE;
			gripState.HoverT = Animate(gripState.HoverT, (in.Hovered || in.Held) ? 1.0f : 0.0f);
			m_Nodes[static_cast<size_t>(gripNode)].Style.Background = t.Accent.WithAlpha(0.15f + 0.5f * gripState.HoverT);

			// Double-click: back to the size the window asks for.
			if (in.Pressed)
			{
				if (m_Time - gripState.ValueT < 0.35f)
				{
					state.WindowSize = {};
				}
				gripState.ValueT = static_cast<float32>(m_Time);

				// Start from the size the window had last frame.
				state.DragRaw = state.WindowSize;
				if (state.DragRaw.X <= 0.0f) state.DragRaw.X = state.Bounds.W > 0.0f ? state.Bounds.W : window.DefaultWidth;
				if (state.DragRaw.Y <= 0.0f) state.DragRaw.Y = state.Bounds.H;
			}
			else if (in.Held && (m_DragLast.X != 0.0f || m_DragLast.Y != 0.0f))
			{
				state.DragRaw = state.DragRaw + m_DragLast;
				Vec2 size = state.DragRaw;

				// The right and bottom edges snap like a moved window's.
				if (t.WindowSnap > 0.0f)
				{
					std::vector<float32> starts, ends;
					CollectSnapEdges(window.Id, false, starts, ends);
					size.X = SnapEdge(state.WindowPosition.X + size.X, ends) - state.WindowPosition.X;
					CollectSnapEdges(window.Id, true, starts, ends);
					size.Y = SnapEdge(state.WindowPosition.Y + size.Y, ends) - state.WindowPosition.Y;
				}

				const float32 minHeight = t.TitleBarHeight + 48.0f;
				const float32 maxWidth = std::max(180.0f, m_Input.DisplaySize.X);
				const float32 maxHeight = std::max(minHeight, m_Input.DisplaySize.Y - state.WindowPosition.Y);
				size.X = std::clamp(size.X, 180.0f, maxWidth);
				size.Y = std::clamp(size.Y, minHeight, maxHeight);
				state.WindowSize = size;

				// Applied this frame already (no one-frame lag behind the cursor).
				m_Nodes[static_cast<size_t>(window.RootNode)].Style.Width = Size::Fixed(size.X);
				Node& content = m_Nodes[static_cast<size_t>(window.ContentNode)];
				content.Style.Height = Size::Fixed(std::max(0.0f, size.Y - t.TitleBarHeight - 1.0f));
				content.Style.ScrollY = true;
			}
		}
	}

	CloseNode(); // window root
	if (!m_Stack.empty())
	{
		m_Stack.pop_back(); // screen placeholder pushed by BeginWindow
	}
}

void Context::CollectSnapEdges(WidgetID self, bool vertical, std::vector<float32>& starts, std::vector<float32>& ends) const
{
	// starts: where a window's left / top edge may go; ends: where its right / bottom edge may go.
	const float32 gap = m_Theme.WindowSnapGap;
	const float32 display = vertical ? m_Input.DisplaySize.Y : m_Input.DisplaySize.X;
	starts.assign({ gap });
	ends.assign({ display - gap });

	for (const auto& [id, state] : m_States)
	{
		// Other windows that were on screen last frame.
		if (id == self || !state.IsWindow || state.LastFrame + 1 < m_Frame || state.Bounds.W <= 0.0f) continue;
		const float32 lo = vertical ? state.Bounds.Y : state.Bounds.X;
		const float32 hi = lo + (vertical ? state.Bounds.H : state.Bounds.W);
		starts.push_back(hi + gap);   // side by side, after it
		starts.push_back(lo);         // aligned with it
		ends.push_back(lo - gap);     // side by side, before it
		ends.push_back(hi);           // aligned with it
	}
}

float32 Context::SnapEdge(float32 edge, const std::vector<float32>& targets) const
{
	float32 best = edge;
	float32 bestDistance = m_Theme.WindowSnap;
	for (float32 target : targets)
	{
		const float32 distance = std::abs(target - edge);
		if (distance < bestDistance)
		{
			bestDistance = distance;
			best = target;
		}
	}
	return best;
}

bool Context::Splitter(std::string_view id, bool vertical, float32& size, float32 min, float32 max, bool invert)
{
	const WidgetID wid = MakeID(id);
	WidgetState& state = State(wid);

	BoxStyle bar;
	bar.Width = vertical ? Size::Fixed(4.0f) : Size::Grow();
	bar.Height = vertical ? Size::Grow() : Size::Fixed(4.0f);
	const int32 node = AddLeaf(wid, bar);
	const Interaction in = Interact(wid, node);
	if (in.Hovered || in.Held) m_Cursor = vertical ? CursorKind::ResizeEW : CursorKind::ResizeNS;
	state.HoverT = Animate(state.HoverT, (in.Hovered || in.Held) ? 1.0f : 0.0f);
	m_Nodes[static_cast<size_t>(node)].Style.Background = Color::Lerp(m_Theme.Separator.WithAlpha(0.0f), m_Theme.Accent, state.HoverT);

	if (!in.Held)
	{
		return false;
	}
	const float32 delta = vertical ? m_DragLast.X : m_DragLast.Y;
	size = std::clamp(size + (invert ? -delta : delta), min, std::max(min, max));
	return delta != 0.0f;
}

bool Context::BeginDragSource(std::string_view type, std::string_view data, std::string_view label)
{
	if (m_LastItemId == 0 || m_ActiveId != m_LastItemId || !m_Input.MouseDown[0])
	{
		return false;
	}
	if (m_Drag.Active)
	{
		return m_Drag.Source == m_LastItemId;
	}

	// A click is not a drag: wait until the mouse has moved a little.
	const Vec2 moved = m_Input.MousePosition - m_PressPosition;
	if (moved.X * moved.X + moved.Y * moved.Y < 36.0f)
	{
		return false;
	}
	m_Drag.Active = true;
	m_Drag.Source = m_LastItemId;
	m_Drag.Payload = { std::string(type), std::string(data), std::string(label) };
	return true;
}

bool Context::GetBoxRect(std::string_view id, Rect& out) const
{
	auto it = m_States.find(MakeID(id));
	if (it == m_States.end() || it->second.Bounds.W <= 0.0f)
	{
		return false;
	}
	out = it->second.Bounds;
	return true;
}

bool Context::GetBoxVisibleRect(std::string_view id, Rect& out) const
{
	auto it = m_States.find(MakeID(id));
	if (it == m_States.end() || it->second.Bounds.W <= 0.0f)
	{
		return false;
	}
	out = it->second.VisibleBounds;
	return true;
}

bool Context::IsDropHovered(std::string_view boxId, std::string_view type) const
{
	Rect rect;
	return IsDragging(type) && GetBoxRect(boxId, rect) && rect.Contains(m_Input.MousePosition);
}

bool Context::TakeUnclaimedDrop(std::string_view type, DragPayload* out, Vec2* where)
{
	if (m_UnclaimedFrame != m_Frame || m_Unclaimed.Type != type) return false;
	if (out) *out = m_Unclaimed;
	if (where) *where = m_UnclaimedAt;
	m_UnclaimedFrame = 0;
	return true;
}

bool Context::AcceptDrop(std::string_view boxId, std::string_view type, DragPayload* out)
{
	const bool released = !m_Input.MouseDown[0] && m_PrevMouseDown[0];
	if (!released || !IsDropHovered(boxId, type))
	{
		return false;
	}
	if (out) *out = m_Drag.Payload;
	m_Drag = {};   // one target takes it
	return true;
}

void Context::OpenPopup(std::string_view id, Vec2 position)
{
	OpenPopup(id);
	m_PopupPosition = position;
}

void Context::OpenPopup(std::string_view id)
{
	m_OpenPopup = MakeID(id);
	m_PopupPosition = m_Input.MousePosition;
	m_PopupOpenedFrame = m_Frame;
}

bool Context::BeginPopup(std::string_view id)
{
	const WidgetID wid = MakeID(id);
	if (m_OpenPopup == 0 || m_OpenPopup != wid)
	{
		return false;
	}

	// Kept inside the display (with last frame's size).
	Vec2 position = m_PopupPosition;
	if (auto it = m_States.find(wid); it != m_States.end() && it->second.Bounds.W > 0.0f)
	{
		position.X = std::min(position.X, m_Input.DisplaySize.X - it->second.Bounds.W - 4.0f);
		position.Y = std::min(position.Y, m_Input.DisplaySize.Y - it->second.Bounds.H - 4.0f);
	}

	BoxStyle menu;
	menu.Dir = Direction::Column;
	menu.Width = Size::Fit();
	menu.Pad = Padding::XY(4.0f, 5.0f);
	menu.Gap = 1.0f;
	menu.Background = Color::Lerp(m_Theme.WindowBg, m_Theme.Widget, 0.25f).WithAlpha(1.0f);
	menu.BorderColor = m_Theme.WidgetBorder;
	menu.BorderWidth = m_Theme.BorderWidth;
	menu.Radius = m_Theme.WidgetRadius;
	menu.DropShadow = m_Theme.WindowShadow;
	menu.Offset = { std::max(0.0f, position.X), std::max(0.0f, position.Y) };

	m_Stack.push_back(m_ScreenRoot);
	OpenRoot(wid, menu, std::numeric_limits<int32>::max() - 1);
	m_IdStack.push_back(wid);
	return true;
}

void Context::EndPopup()
{
	PopID();
	CloseNode();
	if (!m_Stack.empty())
	{
		m_Stack.pop_back();
	}
}

bool Context::MenuItem(std::string_view label, std::string_view shortcut, bool enabled, UI::Icon icon)
{
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);

	BoxStyle row;
	row.Dir = Direction::Row;
	row.Width = Size::Grow();
	row.Height = Size::Fixed(24.0f);
	row.Width.Min = 150.0f;
	row.Pad = Padding{ 6.0f, 0.0f, 12.0f, 0.0f };
	row.Gap = 7.0f;
	row.CrossAlign = Align::Center;
	row.Radius = m_Theme.WidgetRadius - 2.0f;

	const int32 node = OpenNode(id, row);
	const Interaction in = Interact(id, node);
	state.HoverT = Animate(state.HoverT, (in.Hovered && enabled) ? 1.0f : 0.0f);
	m_Nodes[static_cast<size_t>(node)].Style.Background = m_Theme.Accent.WithAlpha(state.HoverT);
	AddIcon(icon, 13.0f, enabled ? Color::Lerp(m_Theme.TextDim, m_Theme.AccentText, 0.35f + 0.65f * state.HoverT) : m_Theme.TextDim.WithAlpha(0.5f));   // (the column is there without one: the names line up)
	AddText(DisplayText(label), m_Theme.FontSize, enabled ? Color::Lerp(m_Theme.Text, m_Theme.AccentText, state.HoverT) : m_Theme.TextDim.WithAlpha(0.6f));
	if (!shortcut.empty())
	{
		Spacer(Size::Fixed(18.0f), Size::Fixed(1.0f));
		Spacer(Size::Grow(), Size::Fixed(1.0f));
		AddText(shortcut, m_Theme.FontSize - 1.0f, Color::Lerp(m_Theme.TextDim, m_Theme.AccentText, 0.7f * state.HoverT));
	}
	CloseNode();

	if (in.Clicked && enabled)
	{
		m_OpenPopup = 0;   // chosen: the menu closes
		return true;
	}
	return false;
}

void Context::MenuSeparator()
{
	BoxStyle line;
	line.Width = Size::Grow();
	line.Height = Size::Fixed(1.0f);
	line.Background = m_Theme.Separator;
	AddLeaf(0, line);
}

void Context::SetTooltip(std::string_view text)
{
	if (m_LastItemHovered && m_HoverTrackId == m_LastItemId && m_Time - m_HoverStart > 0.45f)
	{
		m_Tooltip = std::string(text);
	}
}

float32 Context::AnimateTowards(std::string_view key, float32 target)
{
	WidgetState& state = State(MakeID(std::string(key) + "##anim"));
	state.ValueT = Animate(state.ValueT, target);
	return state.ValueT;
}

bool Context::GetWindowRect(std::string_view title, Rect& out) const
{
	auto it = m_States.find(HashBytes(title.data(), title.size(), kFnvOffset));
	if (it == m_States.end() || !it->second.IsWindow || it->second.Bounds.W <= 0.0f)
	{
		return false;
	}
	out = it->second.Bounds;
	return true;
}

void Context::BeginOverlay(std::string_view id, const BoxStyle& style)
{
	m_Stack.push_back(m_ScreenRoot);   // (as windows: nesting checks see a parent)
	OpenRoot(MakeID(id), style, std::numeric_limits<int32>::max() - 2);
}

void Context::EndOverlay()
{
	m_Stack.pop_back();   // the overlay
	m_Stack.pop_back();   // the screen placeholder
}

void Context::SetWindowPosition(std::string_view title, Vec2 position)
{
	WidgetState& state = m_States[HashBytes(title.data(), title.size(), kFnvOffset)];
	state.IsWindow = true;
	state.WindowPosition = position;
	if (!state.Initialized)
	{
		state.Initialized = true;
		state.Z = m_NextZ;
	}
	state.Z = m_NextZ++;   // on top
}

std::string Context::SaveLayout() const
{
	// "<id> <x> <y> <width> <height>" per window; size 0 = automatic. Sorted: stable files.
	std::vector<std::pair<WidgetID, const WidgetState*>> windows;
	for (const auto& [id, state] : m_States)
	{
		if (state.IsWindow && state.Initialized) windows.emplace_back(id, &state);
	}
	std::sort(windows.begin(), windows.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

	std::string text;
	char line[128];
	for (const auto& [id, state] : windows)
	{
		std::snprintf(line, sizeof(line), "%016llx %.1f %.1f %.1f %.1f\n", static_cast<unsigned long long>(id),
			state->WindowPosition.X, state->WindowPosition.Y, state->WindowSize.X, state->WindowSize.Y);
		text += line;
	}
	return text;
}

void Context::ResetLayout()
{
	for (auto& [id, state] : m_States)
	{
		if (state.IsWindow)
		{
			state.Initialized = false;   // BeginWindow takes WindowOptions::Position again
			state.WindowSize = {};
		}
	}
}

void Context::LoadLayout(std::string_view text)
{
	size_t start = 0;
	while (start < text.size())
	{
		size_t end = text.find('\n', start);
		if (end == std::string_view::npos) end = text.size();
		const std::string line(text.substr(start, end - start));
		start = end + 1;

		unsigned long long id = 0;
		float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
		if (std::sscanf(line.c_str(), "%llx %f %f %f %f", &id, &x, &y, &w, &h) != 5 || id == 0)
		{
			continue;
		}

		WidgetState& state = m_States[static_cast<WidgetID>(id)];
		state.IsWindow = true;
		state.Initialized = true;
		state.WindowPosition = { x, y };
		state.WindowSize = { std::max(0.0f, w), std::max(0.0f, h) };
		state.Z = m_NextZ++;
		state.LastFrame = m_Frame;
	}
}

// ------------------------------------------------------------------------------------------------
// Widgets
// ------------------------------------------------------------------------------------------------

Color Context::Readable(const Color& color) const
{
	auto brightness = [](const Color& c) { return 0.3f * c.R + 0.59f * c.G + 0.11f * c.B; };
	const Color& on = m_Theme.AccentText;
	const bool forAccent = color.R == on.R && color.G == on.G && color.B == on.B;   // over a selected row, a primary button
	if (brightness(m_Theme.WindowBg) < 0.5f || forAccent || brightness(color) < 0.42f) return color;
	const float32 k = 0.40f / brightness(color);
	return { color.R * k, color.G * k, color.B * k, color.A };
}

void Context::Text(std::string_view text, float32 size, const Color& color)
{
	AddText(text, size, Readable(color));
}

void Context::Label(std::string_view text)
{
	AddText(text, m_Theme.FontSize, m_Theme.Text);
}

void Context::LabelColored(std::string_view text, const Color& color)
{
	AddText(text, m_Theme.FontSize, Readable(color));
}

void Context::LabelDim(std::string_view text)
{
	AddText(text, m_Theme.FontSize, m_Theme.TextDim);
}

void Context::Heading(std::string_view text)
{
	AddText(text, m_Theme.HeadingSize, m_Theme.Text);
}

void Context::TextWrapped(std::string_view text)
{
	AddText(text, m_Theme.FontSize, m_Theme.Text, true);
}

bool Context::Button(std::string_view label, const ButtonOptions& options)
{
	const Theme& t = m_Theme;
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);

	BoxStyle style;
	style.Dir = Direction::Row;
	style.Width = options.Width;
	style.Height = Size::Fixed(options.Height > 0.0f ? options.Height : t.WidgetHeight);
	style.Pad = Padding::XY(options.Padding >= 0.0f ? options.Padding : options.AlignLeft ? 8.0f : 11.0f, 0.0f);
	style.CrossAlign = Align::Center;
	style.MainJustify = options.AlignLeft ? Justify::Start : Justify::Center;
	style.Radius = t.WidgetRadius;

	const int32 node = OpenNode(id, style);
	const Interaction in = Interact(id, node);
	state.HoverT = Animate(state.HoverT, in.Hovered || in.Held ? 1.0f : 0.0f);

	BoxStyle& s = m_Nodes[static_cast<size_t>(node)].Style;
	if (options.Primary)
	{
		s.Background = in.Held ? t.Accent : Color::Lerp(t.Accent, t.AccentHover, state.HoverT);
	}
	else
	{
		s.Background = in.Held ? t.WidgetActive : options.Flat ? t.WidgetHover.WithAlpha(0.55f * state.HoverT) : Color::Lerp(t.Widget, t.WidgetHover, state.HoverT);
	}

	const Color textColor = options.TextColor.IsVisible() ? options.TextColor : options.Primary ? (options.Dim ? t.AccentText.WithAlpha(0.6f) : t.AccentText) : (options.Dim ? t.TextDim : t.Text);
	const std::string_view shown = DisplayText(label);
	if (options.Icon != UI::Icon::None)
	{
		if (shown.empty())
		{
			s.Pad = Padding::XY(0.0f, 0.0f);   // icon buttons are often narrow (24 px): keep the icon centred
		}
		else
		{
			s.Gap = 6.0f;
		}
		AddIcon(options.Icon, options.IconSize > 0.0f ? options.IconSize : 13.0f, options.IconColor.IsVisible() ? options.IconColor.WithAlpha(options.IconColor.A * textColor.A) : textColor);
	}
	if (!shown.empty() || options.Icon == UI::Icon::None)
	{
		AddText(shown, t.FontSize, textColor);
	}
	if (options.TrailIcon != UI::Icon::None)
	{
		if (options.AlignLeft)
		{
			BoxStyle push;   // the icon to the right edge
			push.Width = Size::Grow();
			push.Height = Size::Fixed(1.0f);
			AddLeaf(0, push);
		}
		else
		{
			s.Gap = 6.0f;
		}
		AddIcon(options.TrailIcon, 10.0f, Color::Lerp(t.TextDim, textColor, 0.5f + 0.5f * state.HoverT));
	}
	CloseNode();

	return in.Clicked;
}

bool Context::InRow() const
{
	return !m_Stack.empty() && m_Stack.back() >= 0 && m_Nodes[static_cast<size_t>(m_Stack.back())].Style.Dir == Direction::Row;
}

void Context::OpenProperty(std::string_view label)
{
	const Theme& t = m_Theme;
	const bool inRow = InRow();
	BoxStyle row;
	row.Dir = Direction::Row;
	row.Width = Size::Grow();
	row.Gap = 6.0f;
	row.CrossAlign = Align::Center;
	OpenNode(0, row);
	const std::string_view shown = DisplayText(label);
	if (inRow && shown.empty()) return;
	BoxStyle name;
	name.Width = inRow ? Size::Fit() : Size::Percent(t.LabelWidth);
	name.Height = Size::Fixed(t.WidgetHeight);
	name.MainJustify = Justify::Center;
	name.ClipChildren = true;
	OpenNode(0, name);
	if (!shown.empty()) AddText(shown, t.FontSize, Color::Lerp(t.TextDim, t.Text, 0.6f));
	CloseNode();
}

bool Context::Checkbox(std::string_view label, bool& value)
{
	const Theme& t = m_Theme;
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);

	// A property like the others: its name in the label column. In a row, or too long for that
	// column: the box, then its name.
	const std::string_view shown = DisplayText(label);
	const float32 textWidth = m_Font ? m_Font->MeasureText(shown, t.FontSize).X : 0.0f;
	const bool property = !InRow() && !shown.empty() && (state.Bounds.W <= 0.0f || textWidth <= state.Bounds.W * t.LabelWidth);

	BoxStyle row;
	row.Dir = Direction::Row;
	row.Gap = 6.0f;
	row.CrossAlign = Align::Center;
	row.Height = Size::Fixed(t.WidgetHeight);
	if (!InRow()) row.Width = Size::Grow();

	const int32 node = OpenNode(id, row);
	const Interaction in = Interact(id, node);
	const bool mixed = (m_NextMixedMask & 1u) != 0;
	m_NextMixedMask = 0;

	if (in.Clicked)
	{
		value = mixed ? true : !value;   // mixed: a click turns them all on (like Unity)
	}
	m_LastChangedMask = in.Clicked ? 1u : 0u;

	state.HoverT = Animate(state.HoverT, in.Hovered ? 1.0f : 0.0f);
	state.ValueT = Animate(state.ValueT, value && !mixed ? 1.0f : 0.0f);

	if (property)
	{
		BoxStyle name;
		name.Width = Size::Percent(t.LabelWidth);
		name.Height = Size::Fixed(t.WidgetHeight);
		name.MainJustify = Justify::Center;
		name.ClipChildren = true;
		OpenNode(0, name);
		AddText(shown, t.FontSize, Color::Lerp(t.TextDim, t.Text, 0.6f));
		CloseNode();
	}

	BoxStyle box;
	box.Width = Size::Fixed(17.0f);
	box.Height = Size::Fixed(17.0f);
	box.Radius = 3.0f;
	box.CrossAlign = Align::Center;
	box.MainJustify = Justify::Center;
	box.Background = Color::Lerp(t.Field, Color::Lerp(t.Accent, t.AccentHover, state.HoverT), state.ValueT);
	box.BorderColor = Color::Lerp(Color::Lerp(t.FieldBorder, t.FieldHover, state.HoverT), t.Accent, state.ValueT);
	box.BorderWidth = t.BorderWidth;

	OpenNode(0, box);
	if (mixed && !in.Clicked)
	{
		// A dash in the box: some objects have it on, some off.
		BoxStyle dash;
		dash.Width = Size::Fixed(9.0f);
		dash.Height = Size::Fixed(2.0f);
		dash.Background = t.Text;
		AddLeaf(0, dash);
	}
	else if (state.ValueT > 0.01f)
	{
		AddIcon(UI::Icon::Check, 12.0f, t.AccentText.WithAlpha(state.ValueT));
	}
	CloseNode();

	if (!property) AddText(shown, t.FontSize, t.Text);
	CloseNode();

	return in.Clicked;
}

bool Context::Toggle(std::string_view label, bool& value)
{
	const Theme& t = m_Theme;
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);

	BoxStyle row;
	row.Dir = Direction::Row;
	row.Gap = 7.0f;
	row.CrossAlign = Align::Center;
	row.Height = Size::Fixed(t.WidgetHeight);

	const int32 node = OpenNode(id, row);
	const Interaction in = Interact(id, node);

	if (in.Clicked)
	{
		value = !value;
	}

	state.HoverT = Animate(state.HoverT, in.Hovered ? 1.0f : 0.0f);
	state.ValueT = Animate(state.ValueT, value ? 1.0f : 0.0f);
	const float32 k = state.ValueT;

	BoxStyle track;
	track.Width = Size::Fixed(30.0f);
	track.Height = Size::Fixed(16.0f);
	track.Radius = 8.0f;
	track.Background = Color::Lerp(Color::Lerp(t.Field, t.Widget, state.HoverT), t.Accent, k);
	track.BorderColor = Color::Lerp(t.FieldBorder, t.Accent, k);
	track.BorderWidth = t.BorderWidth;
	OpenNode(0, track);

	BoxStyle knob;
	knob.Floating = true;
	knob.Width = Size::Fixed(11.0f);
	knob.Height = Size::Fixed(11.0f);
	knob.Radius = 5.5f;
	knob.Background = Color::Lerp(t.TextDim, t.Knob, k);
	knob.Anchor = { k, 0.5f };
	knob.Pivot = { k, 0.5f };
	knob.Offset = { 2.5f - 5.0f * k, 0.0f };
	AddLeaf(0, knob);

	CloseNode(); // track

	AddText(DisplayText(label), t.FontSize, t.Text);
	CloseNode();

	return in.Clicked;
}

const char* Context::MixedText() const
{
	return m_Font && m_Font->HasGlyph(0x2014) ? "\xE2\x80\x94" : "--";   // em dash
}

bool Context::DragField(WidgetID id, float32& value, float32 speed, float32 min, float32 max, const char* format, const Color* axis, bool mixed)
{
	const Theme& t = m_Theme;
	WidgetState& state = State(id);

	BoxStyle field;
	field.Dir = Direction::Row;
	field.Width = Size::Grow();
	field.Height = Size::Fixed(t.WidgetHeight - 2.0f);
	field.Pad = Padding{ axis ? 8.0f : 7.0f, 0.0f, 4.0f, 0.0f };
	field.CrossAlign = Align::Center;
	field.Radius = t.WidgetRadius - 1.0f;
	field.ClipChildren = true;

	const int32 node = OpenNode(id, field);
	const Interaction in = Interact(id, node);
	if (in.Hovered || in.Held) m_Cursor = CursorKind::ResizeEW;

	bool changed = false;
	if (in.Held && m_DragLast.X != 0.0f)
	{
		float32 newValue = value + m_DragLast.X * speed;
		if (max > min) newValue = std::clamp(newValue, min, max);
		changed = newValue != value;
		value = newValue;
	}

	state.HoverT = Animate(state.HoverT, in.Hovered || in.Held ? 1.0f : 0.0f);
	BoxStyle& s = m_Nodes[static_cast<size_t>(node)].Style;
	s.Background = t.Field;
	s.BorderColor = in.Held ? t.Accent : Color::Lerp(t.FieldBorder, t.FieldHover, state.HoverT);
	s.BorderWidth = t.BorderWidth;
	if (axis)
	{
		// X red, Y green, Z blue: a band on the left.
		BoxStyle band;
		band.Floating = true;
		band.Offset = { -field.Pad.Left, 0.0f };
		band.Width = Size::Fixed(3.0f);
		band.Height = Size::Fixed(field.Height.Value);
		band.Background = *axis;
		AddLeaf(0, band);
	}

	char text[64];
	std::snprintf(text, sizeof(text), format, static_cast<double>(value));
	// Mixed: a dash until it is dragged (then every object gets the new value).
	AddText(mixed && !changed && !in.Held ? MixedText() : text, t.FontSize, mixed && !in.Held ? t.TextDim : t.Text);

	CloseNode();
	return changed;
}

bool Context::DragFloat(std::string_view label, float32& value, float32 speed, float32 min, float32 max, const char* format)
{
	OpenProperty(label);
	const bool mixed = (m_NextMixedMask & 1u) != 0;
	m_NextMixedMask = 0;
	const bool changed = DragField(MakeID(label), value, speed, min, max, format, nullptr, mixed);
	m_LastChangedMask = changed ? 1u : 0u;
	CloseNode();
	return changed;
}

bool Context::DragFloat3(std::string_view label, float32 values[3], float32 speed, const char* format)
{
	static const Color axes[3] = { Color::Hex(0xC8322B), Color::Hex(0x4E9A1E), Color::Hex(0x2763C4) };

	OpenProperty(label);

	const WidgetID base = MakeID(label);
	const uint32 mixed = m_NextMixedMask;
	m_NextMixedMask = 0;
	uint32 changedMask = 0;
	for (int i = 0; i < 3; ++i)
	{
		// Derived ids: one per axis, stable across frames.
		if (DragField(base * 31u + static_cast<WidgetID>(i + 1), values[i], speed, 0.0f, 0.0f, format, &axes[i], (mixed >> i) & 1u))
		{
			changedMask |= 1u << i;
		}
	}
	m_LastChangedMask = changedMask;

	CloseNode();
	return changedMask != 0;
}

bool Context::SliderFloat(std::string_view label, float32& value, float32 min, float32 max, const char* format)
{
	const Theme& t = m_Theme;
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);
	const bool mixed = (m_NextMixedMask & 1u) != 0;
	m_NextMixedMask = 0;

	// A field filled up to its value: press or drag anywhere in it.
	OpenProperty(label);
	BoxStyle area;
	area.Dir = Direction::Row;
	area.Width = Size::Grow();
	area.Height = Size::Fixed(t.WidgetHeight - 2.0f);
	area.Pad = Padding::XY(7.0f, 0.0f);
	area.CrossAlign = Align::Center;
	area.Radius = t.WidgetRadius - 1.0f;
	area.ClipChildren = true;

	const int32 areaNode = OpenNode(id, area);
	const Interaction in = Interact(id, areaNode);
	if (in.Hovered || in.Held) m_Cursor = CursorKind::ResizeEW;

	bool changed = false;
	if (in.Held && state.Bounds.W > 0.0f && max > min)
	{
		const float32 k = Clamp01((m_Input.MousePosition.X - state.Bounds.X) / state.Bounds.W);
		const float32 newValue = min + k * (max - min);
		changed = newValue != value;
		value = newValue;
	}

	state.HoverT = Animate(state.HoverT, in.Hovered || in.Held ? 1.0f : 0.0f);
	const float32 k = max > min ? Clamp01((value - min) / (max - min)) : 0.0f;
	m_LastChangedMask = changed ? 1u : 0u;

	BoxStyle& s = m_Nodes[static_cast<size_t>(areaNode)].Style;
	s.Background = t.Field;
	s.BorderColor = in.Held ? t.Accent : Color::Lerp(t.FieldBorder, t.FieldHover, state.HoverT);
	s.BorderWidth = t.BorderWidth;

	const bool unknown = mixed && !in.Held;
	BoxStyle fill;
	fill.Floating = true;
	fill.Offset = { -area.Pad.Left + 1.0f, 1.0f };
	fill.Width = Size::Fixed(std::max(0.0f, (state.Bounds.W - 2.0f) * k));
	fill.Height = Size::Fixed(area.Height.Value - 2.0f);
	fill.Radius = area.Radius - 1.0f;
	fill.Background = Color::Lerp(t.Accent, t.AccentHover, state.HoverT).WithAlpha(unknown ? 0.15f : 0.55f);
	if (fill.Width.Value > 0.5f) AddLeaf(0, fill);

	char valueText[64];
	std::snprintf(valueText, sizeof(valueText), format, static_cast<double>(value));
	AddText(unknown ? MixedText() : valueText, t.FontSize, unknown ? t.TextDim : t.Text);
	CloseNode(); // area
	CloseNode(); // property

	return changed;
}

void Context::ProgressBar(float32 fraction, std::string_view overlay)
{
	const Theme& t = m_Theme;

	BoxStyle bar;
	bar.Dir = Direction::Row;
	bar.Width = Size::Grow();
	bar.Height = Size::Fixed(t.WidgetHeight * 0.75f);
	bar.Radius = t.WidgetRadius;
	bar.Background = t.Widget;
	bar.ClipChildren = true;
	OpenNode(0, bar);

	BoxStyle fill;
	fill.Width = Size::Percent(Clamp01(fraction));
	fill.Height = Size::Grow();
	fill.Radius = t.WidgetRadius;
	fill.Background = t.Accent;
	AddLeaf(0, fill);

	if (!overlay.empty())
	{
		const int32 text = AddText(overlay, t.FontSize - 1.0f, t.Text);
		BoxStyle& s = m_Nodes[static_cast<size_t>(text)].Style;
		s.Floating = true;
		s.Anchor = { 0.5f, 0.5f };
		s.Pivot = { 0.5f, 0.5f };
	}

	CloseNode();
}

bool Context::InputText(std::string_view label, std::string& value, const InputTextOptions& options)
{
	const Theme& t = m_Theme;
	const WidgetID id = MakeID(label);
	WidgetState& state = State(id);
	m_LastItemSubmitted = false;

	// Tab pressed in the previous field: this one takes the focus.
	if (m_FocusNextAfter != 0 && m_PreviousTextField == m_FocusNextAfter)
	{
		m_FocusId = id;
		m_FocusNextAfter = 0;
		m_Edit = {};
		m_Edit.Cursor = value.size();
		m_Edit.Anchor = 0;
	}
	m_PreviousTextField = id;

	const std::string_view display = DisplayText(label);
	const float32 fontSize = t.FontSize;
	const float32 padX = 7.0f;
	const bool multi = options.Lines > 1 && !options.Password;
	const float32 rowHeight = m_Font ? m_Font->GetLineHeight(fontSize) : fontSize * 1.25f;
	const float32 padY = multi ? 4.0f : 0.0f;

	if (!display.empty()) OpenProperty(label);
	else
	{
		BoxStyle column;
		column.Dir = Direction::Column;
		column.Width = options.Width;
		OpenNode(0, column);
	}

	BoxStyle field;
	field.Dir = Direction::Row;
	field.Width = Size::Grow();
	field.Height = Size::Fixed(multi ? rowHeight * static_cast<float32>(options.Lines) + 2.0f * padY : t.WidgetHeight);
	field.Pad = Padding::XY(padX, padY);
	field.Radius = t.WidgetRadius;
	field.ClipChildren = true;

	const int32 fieldNode = OpenNode(id, field);
	const Interaction in = Interact(id, fieldNode);
	if (in.Hovered || in.Held) m_Cursor = CursorKind::Text;
	const bool wasFocused = m_FocusId == id;

	// ---- Text as displayed (password: one bullet per character) ----
	const bool bulletAvailable = m_Font && m_Font->HasGlyph(0x2022);
	auto buildShown = [&](const std::string& source) -> std::string
	{
		if (!options.Password)
		{
			return source;
		}
		const size_t count = CountCodepoints(source);
		std::string shown;
		for (size_t i = 0; i < count; ++i)
		{
			shown += bulletAvailable ? "\xE2\x80\xA2" : "*";
		}
		return shown;
	};

	// Caret positions (UI units) at every code point boundary of `source`.
	std::vector<size_t> offsets;     // byte offsets in value
	std::vector<float32> positions;  // x from the start of its line
	std::vector<size_t> caretLines;  // the line of each
	auto computeCarets = [&]()
	{
		offsets.clear();
		positions.clear();
		caretLines.clear();
		if (!m_Font)
		{
			offsets.push_back(0);
			positions.push_back(0.0f);
			caretLines.push_back(0);
			return;
		}

		const std::string shown = buildShown(value);
		const float32 scale = fontSize / Font::kBaseSize;
		float32 pen = 0.0f;
		uint32 previous = 0;
		size_t valueOffset = 0;
		size_t i = 0;

		offsets.push_back(0);
		positions.push_back(0.0f);
		caretLines.push_back(0);
		size_t line = 0;

		while (i < shown.size())
		{
			const uint32 cp = Font::DecodeUtf8(shown, i);
			if (cp == '\n')
			{
				pen = 0.0f;   // the next line starts at the left
				previous = 0;
				++line;
			}
			else
			{
				if (previous) pen += m_Font->GetKerning(previous, cp) * scale;
				pen += m_Font->GetGlyph(cp).Advance * scale;
				previous = cp;
			}

			valueOffset = NextOffset(value, valueOffset);
			offsets.push_back(valueOffset);
			positions.push_back(pen);
			caretLines.push_back(line);
		}
	};

	auto indexOf = [&](size_t byteOffset) -> size_t
	{
		for (size_t k = 0; k < offsets.size(); ++k)
		{
			if (offsets[k] >= byteOffset) return k;
		}
		return offsets.size() - 1;
	};

	auto offsetAtMouse = [&]() -> size_t
	{
		const float32 localX = m_Input.MousePosition.X - (state.Bounds.X + padX) + m_Edit.ScrollX;
		const float32 localY = m_Input.MousePosition.Y - (state.Bounds.Y + padY) + m_Edit.ScrollY;
		const size_t row = multi ? static_cast<size_t>(std::clamp(std::floor(localY / rowHeight), 0.0f, static_cast<float32>(caretLines.back()))) : 0;
		size_t best = 0;
		float32 bestDistance = 1e9f;
		for (size_t k = 0; k < positions.size(); ++k)
		{
			if (caretLines[k] != row) continue;
			const float32 distance = std::abs(positions[k] - localX);
			if (distance < bestDistance)
			{
				bestDistance = distance;
				best = k;
			}
		}
		return offsets[best];
	};

	computeCarets();

	// ---- Mouse ----
	if (in.Pressed)
	{
		if (!wasFocused)
		{
			m_Edit = {};
		}
		m_FocusId = id;

		const bool doubleClick = m_LastClickId == id && (m_Time - m_LastClickTime) < 0.35f;
		m_LastClickId = id;
		m_LastClickTime = m_Time;

		if (doubleClick)
		{
			m_Edit.Anchor = 0;
			m_Edit.Cursor = value.size();
		}
		else
		{
			m_Edit.Cursor = offsetAtMouse();
			m_Edit.Anchor = m_Edit.Cursor;
		}
		m_Edit.BlinkTime = 0.0f;
	}
	else if (in.Held && m_FocusId == id && (m_Time - m_LastClickTime) >= 0.35f)
	{
		// Drag to select.
		m_Edit.Cursor = offsetAtMouse();
	}

	const bool focused = m_FocusId == id;
	bool changed = false;

	// ---- Keyboard ----
	if (focused)
	{
		m_Edit.Cursor = std::min(m_Edit.Cursor, value.size());
		m_Edit.Anchor = std::min(m_Edit.Anchor, value.size());

		auto hasSelection = [&]() { return m_Edit.Cursor != m_Edit.Anchor; };
		auto selectionStart = [&]() { return std::min(m_Edit.Cursor, m_Edit.Anchor); };
		auto selectionEnd = [&]() { return std::max(m_Edit.Cursor, m_Edit.Anchor); };

		auto deleteSelection = [&]()
		{
			if (!hasSelection()) return;
			value.erase(selectionStart(), selectionEnd() - selectionStart());
			m_Edit.Cursor = m_Edit.Anchor = selectionStart();
			changed = true;
		};

		auto insertText = [&](const std::string& text)
		{
			deleteSelection();
			std::string accepted = text;
			if (options.MaxLength > 0)
			{
				const size_t current = CountCodepoints(value);
				if (current >= options.MaxLength) return;
				// Trim to the remaining capacity (on code point boundaries).
				size_t keep = 0, count = 0;
				while (keep < accepted.size() && count < options.MaxLength - current)
				{
					keep = NextOffset(accepted, keep);
					++count;
				}
				accepted.resize(keep);
			}
			if (accepted.empty()) return;
			value.insert(m_Edit.Cursor, accepted);
			m_Edit.Cursor += accepted.size();
			m_Edit.Anchor = m_Edit.Cursor;
			changed = true;
		};

		auto moveTo = [&](size_t offset, bool extend)
		{
			m_Edit.Cursor = offset;
			if (!extend) m_Edit.Anchor = offset;
		};
		// Lines (bytes): where the cursor's starts and ends, and the same column on the one above / below.
		auto lineStart = [&](size_t at) { const size_t n = at == 0 ? std::string::npos : value.rfind('\n', at - 1); return n == std::string::npos ? size_t(0) : n + 1; };
		auto lineEnd = [&](size_t at) { const size_t n = value.find('\n', at); return n == std::string::npos ? value.size() : n; };
		auto column = [&](size_t at) { return CountCodepoints(std::string_view(value).substr(lineStart(at), at - lineStart(at))); };
		auto atColumn = [&](size_t start, size_t wanted)
		{
			size_t at = start;
			for (size_t c = 0; c < wanted && at < value.size() && value[at] != '\n'; ++c) at = NextOffset(value, at);
			return at;
		};

		for (const KeyEvent& key : m_Input.Keys)
		{
			m_Edit.BlinkTime = 0.0f;

			switch (key.Key)
			{
			case KeyCode::Left:
				if (hasSelection() && !key.Shift) moveTo(selectionStart(), false);
				else moveTo(key.Ctrl ? PrevWord(value, m_Edit.Cursor) : PrevOffset(value, m_Edit.Cursor), key.Shift);
				break;
			case KeyCode::Right:
				if (hasSelection() && !key.Shift) moveTo(selectionEnd(), false);
				else moveTo(key.Ctrl ? NextWord(value, m_Edit.Cursor) : NextOffset(value, m_Edit.Cursor), key.Shift);
				break;
			case KeyCode::Home:
				moveTo(multi && !key.Ctrl ? lineStart(m_Edit.Cursor) : 0, key.Shift);
				break;
			case KeyCode::End:
				moveTo(multi && !key.Ctrl ? lineEnd(m_Edit.Cursor) : value.size(), key.Shift);
				break;
			case KeyCode::Up:
				if (multi && lineStart(m_Edit.Cursor) > 0) moveTo(atColumn(lineStart(lineStart(m_Edit.Cursor) - 1), column(m_Edit.Cursor)), key.Shift);
				else moveTo(0, key.Shift);
				break;
			case KeyCode::Down:
				if (multi && lineEnd(m_Edit.Cursor) < value.size()) moveTo(atColumn(lineEnd(m_Edit.Cursor) + 1, column(m_Edit.Cursor)), key.Shift);
				else moveTo(value.size(), key.Shift);
				break;
			case KeyCode::Backspace:
				if (hasSelection()) deleteSelection();
				else if (m_Edit.Cursor > 0)
				{
					const size_t from = key.Ctrl ? PrevWord(value, m_Edit.Cursor) : PrevOffset(value, m_Edit.Cursor);
					value.erase(from, m_Edit.Cursor - from);
					m_Edit.Cursor = m_Edit.Anchor = from;
					changed = true;
				}
				break;
			case KeyCode::Delete:
				if (hasSelection()) deleteSelection();
				else if (m_Edit.Cursor < value.size())
				{
					const size_t to = key.Ctrl ? NextWord(value, m_Edit.Cursor) : NextOffset(value, m_Edit.Cursor);
					value.erase(m_Edit.Cursor, to - m_Edit.Cursor);
					changed = true;
				}
				break;
			case KeyCode::A:
				if (key.Ctrl) { m_Edit.Anchor = 0; m_Edit.Cursor = value.size(); }
				break;
			case KeyCode::C:
			case KeyCode::X:
				// Never copy a password out of its field.
				if (key.Ctrl && hasSelection() && !options.Password && SetClipboardText)
				{
					SetClipboardText(value.substr(selectionStart(), selectionEnd() - selectionStart()));
					if (key.Key == KeyCode::X) deleteSelection();
				}
				break;
			case KeyCode::V:
				if (key.Ctrl && GetClipboardText)
				{
					std::string pasted = GetClipboardText();
					std::erase_if(pasted, [multi](char c) { return c == '\r' || c == '\t' || (c == '\n' && !multi); });
					insertText(pasted);
				}
				break;
			case KeyCode::Enter:
				if (multi && !key.Ctrl)
				{
					insertText("\n");   // a new line; Ctrl+Enter is done
					break;
				}
				m_LastItemSubmitted = true;
				m_FocusId = 0;
				break;
			case KeyCode::Escape:
				m_FocusId = 0;
				break;
			case KeyCode::Tab:
				m_FocusNextAfter = id;
				m_FocusNextFrame = m_Frame;
				m_FocusId = 0;
				break;
			default:
				break;
			}

			if (m_FocusId != id) break;
		}

		if (m_FocusId == id)
		{
			for (uint32 cp : m_Input.Characters)
			{
				if (cp < 32 || cp == 127) continue; // control characters come through Keys
				std::string utf8;
				AppendUtf8(utf8, cp);
				insertText(utf8);
				m_Edit.BlinkTime = 0.0f;
			}
		}

		// Keys are consumed: a field focused later this frame (Tab) must not replay them.
		m_Input.Keys.clear();
		m_Input.Characters.clear();

		if (changed)
		{
			computeCarets();
		}

		m_Edit.BlinkTime += m_Input.DeltaTime;
	}

	// ---- Visuals ----
	const bool stillFocused = m_FocusId == id;
	state.HoverT = Animate(state.HoverT, in.Hovered || stillFocused ? 1.0f : 0.0f);
	state.ValueT = Animate(state.ValueT, stillFocused ? 1.0f : 0.0f);

	BoxStyle& fs = m_Nodes[static_cast<size_t>(fieldNode)].Style;
	fs.Background = t.Field;
	fs.BorderColor = Color::Lerp(Color::Lerp(t.FieldBorder, t.FieldHover, state.HoverT), t.Accent, state.ValueT);
	fs.BorderWidth = t.BorderWidth;

	const float32 innerWidth = std::max(1.0f, state.Bounds.W - 2.0f * padX);
	float32 textWidth = 0.0f;
	for (float32 x : positions) textWidth = std::max(textWidth, x);
	const float32 innerHeight = std::max(1.0f, state.Bounds.H - 2.0f * padY);
	// Where a caret is in the field: x, and the top of its line (several lines) or the middle.
	auto caretRow = [&](size_t offset) { return multi ? static_cast<float32>(caretLines[indexOf(offset)]) * rowHeight : 0.0f; };
	const float32 lineHeight = m_Font ? m_Font->GetLineHeight(fontSize) : fontSize;

	if (stillFocused)
	{
		// Keep the caret visible (horizontal scrolling).
		const float32 caretX = positions[indexOf(m_Edit.Cursor)];
		if (caretX - m_Edit.ScrollX > innerWidth - 2.0f) m_Edit.ScrollX = caretX - innerWidth + 2.0f;
		if (caretX - m_Edit.ScrollX < 0.0f) m_Edit.ScrollX = caretX;
		m_Edit.ScrollX = std::clamp(m_Edit.ScrollX, 0.0f, std::max(0.0f, textWidth - innerWidth + 2.0f));
		if (multi)
		{
			const float32 caretY = caretRow(m_Edit.Cursor);
			if (caretY + rowHeight - m_Edit.ScrollY > innerHeight) m_Edit.ScrollY = caretY + rowHeight - innerHeight;
			if (caretY - m_Edit.ScrollY < 0.0f) m_Edit.ScrollY = caretY;
			m_Edit.ScrollY = std::max(m_Edit.ScrollY, 0.0f);
		}

		// Selection highlight.
		if (m_Edit.Cursor != m_Edit.Anchor && multi)
		{
			// A band on each line it covers.
			const size_t from = indexOf(std::min(m_Edit.Cursor, m_Edit.Anchor)), to = indexOf(std::max(m_Edit.Cursor, m_Edit.Anchor));
			for (size_t line = caretLines[from]; line <= caretLines[to]; ++line)
			{
				float32 x0 = 1e9f, x1 = 0.0f;
				for (size_t k = from; k <= to; ++k)
				{
					if (caretLines[k] != line) continue;
					x0 = std::min(x0, positions[k]);
					x1 = std::max(x1, positions[k] + (k < to && caretLines[k + 1] != line ? 4.0f : 0.0f));   // (the line break)
				}
				if (x0 > x1) continue;
				BoxStyle band;
				band.Floating = true;
				band.Width = Size::Fixed(std::max(x1 - x0, 1.0f));
				band.Height = Size::Fixed(rowHeight);
				band.Offset = { x0 - m_Edit.ScrollX, static_cast<float32>(line) * rowHeight - m_Edit.ScrollY };
				band.Radius = 2.0f;
				band.Background = t.Accent.WithAlpha(0.35f);
				AddLeaf(0, band);
			}
		}
		else if (m_Edit.Cursor != m_Edit.Anchor)
		{
			const float32 x0 = positions[indexOf(std::min(m_Edit.Cursor, m_Edit.Anchor))];
			const float32 x1 = positions[indexOf(std::max(m_Edit.Cursor, m_Edit.Anchor))];

			BoxStyle selection;
			selection.Floating = true;
			selection.Width = Size::Fixed(x1 - x0);
			selection.Height = Size::Fixed(lineHeight);
			selection.Anchor = { 0.0f, 0.5f };
			selection.Pivot = { 0.0f, 0.5f };
			selection.Offset = { x0 - m_Edit.ScrollX, 0.0f };
			selection.Radius = 3.0f;
			selection.Background = t.Accent.WithAlpha(0.35f);
			AddLeaf(0, selection);
		}
	}

	const float32 scroll = stillFocused ? m_Edit.ScrollX : 0.0f;

	if (value.empty())
	{
		if (!options.Placeholder.empty())
		{
			const int32 placeholder = AddText(options.Placeholder, fontSize, t.TextDim.WithAlpha(0.75f));
			BoxStyle& ps = m_Nodes[static_cast<size_t>(placeholder)].Style;
			ps.Floating = true;
			ps.Anchor = { 0.0f, multi ? 0.0f : 0.5f };
			ps.Pivot = { 0.0f, multi ? 0.0f : 0.5f };
		}
	}
	else if (multi)
	{
		// A text per line (only those that show), at its row.
		const float32 scrollY = stillFocused ? m_Edit.ScrollY : 0.0f;
		size_t start = 0, line = 0;
		while (start <= value.size())
		{
			const size_t end = std::min(value.find('\n', start), value.size());
			const float32 y = static_cast<float32>(line) * rowHeight - scrollY;
			if (y > -rowHeight && y < innerHeight && end > start)
			{
				const int32 text = AddText(std::string_view(value).substr(start, end - start), fontSize, t.Text);
				BoxStyle& ts = m_Nodes[static_cast<size_t>(text)].Style;
				ts.Floating = true;
				ts.Offset = { -scroll, y };
			}
			if (end >= value.size()) break;
			start = end + 1;
			++line;
		}
	}
	else
	{
		const int32 text = AddText(buildShown(value), fontSize, t.Text);
		BoxStyle& ts = m_Nodes[static_cast<size_t>(text)].Style;
		ts.Floating = true;
		ts.Anchor = { 0.0f, 0.5f };
		ts.Pivot = { 0.0f, 0.5f };
		ts.Offset = { -scroll, 0.0f };
	}

	// Blinking caret (solid right after any edit / move).
	if (stillFocused && std::fmod(m_Edit.BlinkTime, 1.06f) < 0.6f)
	{
		BoxStyle caret;
		caret.Floating = true;
		caret.Width = Size::Fixed(1.5f);
		caret.Height = Size::Fixed(lineHeight * 0.9f);
		caret.Anchor = { 0.0f, multi ? 0.0f : 0.5f };
		caret.Pivot = { 0.0f, multi ? 0.0f : 0.5f };
		caret.Offset = { positions[indexOf(m_Edit.Cursor)] - scroll, multi ? caretRow(m_Edit.Cursor) - m_Edit.ScrollY + rowHeight * 0.05f : 0.0f };
		caret.Background = t.Text;
		AddLeaf(0, caret);
	}

	CloseNode(); // field
	CloseNode(); // column

	return changed;
}

int32 Context::AddIcon(UI::Icon icon, float32 size, const Color& color)
{
	BoxStyle style;
	style.Width = Size::Fixed(size);
	style.Height = Size::Fixed(size);
	const int32 index = AddLeaf(0, style);
	Node& node = m_Nodes[static_cast<size_t>(index)];
	node.Content = ContentType::Icon;
	node.Texture = static_cast<uint32>(icon);
	node.TextColor = color;
	return index;
}

void Context::Symbol(UI::Icon icon, float32 size, const Color& color)
{
	AddIcon(icon, size, Readable(color));
}

void Context::Line(Vec2 from, Vec2 to, float32 width, const Color& color)
{
	const float32 pad = width + 2.0f;   // (a flat line still has a box to be seen in)
	const Vec2 corner{ std::min(from.X, to.X) - pad, std::min(from.Y, to.Y) - pad };
	BoxStyle style;
	style.Floating = true;
	style.Offset = corner;
	style.Width = Size::Fixed(std::abs(to.X - from.X) + 2.0f * pad);
	style.Height = Size::Fixed(std::abs(to.Y - from.Y) + 2.0f * pad);
	Node& node = m_Nodes[static_cast<size_t>(AddLeaf(0, style))];
	node.Content = ContentType::Line;
	node.TextColor = color;
	node.LineFrom = { from.X - corner.X, from.Y - corner.Y };
	node.LineTo = { to.X - corner.X, to.Y - corner.Y };
	node.LineWidth = width;
}

void Context::Image(uint32 texture, Vec2 size, float32 radius, bool live)
{
	BoxStyle style;
	style.Width = Size::Fixed(size.X);
	style.Height = Size::Fixed(size.Y);

	const int32 index = AddLeaf(0, style);
	Node& node = m_Nodes[static_cast<size_t>(index)];
	node.Content = ContentType::Image;
	node.Texture = texture;
	node.ImageRadius = radius;
	node.LiveImage = live;
}

void Context::Separator()
{
	BoxStyle style;
	style.Width = Size::Grow();
	style.Height = Size::Fixed(1.0f);
	style.Background = m_Theme.Separator;
	AddLeaf(0, style);
}

void Context::Spacer(Size width, Size height)
{
	BoxStyle style;
	style.Width = width;
	style.Height = height;
	AddLeaf(0, style);
}

// ------------------------------------------------------------------------------------------------
// Layout
// ------------------------------------------------------------------------------------------------

void Context::ResolveLayout(int32 root, Vec2 available)
{
	(void)available;

	FitSize(root, true);
	GrowSize(root, true);
	ComputeTextHeights(root);
	FitSize(root, false);
	GrowSize(root, false);

	const Node& node = m_Nodes[static_cast<size_t>(root)];
	const Rect screen{ 0.0f, 0.0f, m_Input.DisplaySize.X, m_Input.DisplaySize.Y };
	Position(root, node.Style.Offset.X, node.Style.Offset.Y, screen);
}

void Context::FitSize(int32 index, bool horizontal)
{
	// Children first (post-order).
	for (int32 c = m_Nodes[static_cast<size_t>(index)].FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		FitSize(c, horizontal);
	}

	Node& n = m_Nodes[static_cast<size_t>(index)];
	const Size& size = horizontal ? n.Style.Width : n.Style.Height;
	const bool mainAxis = (n.Style.Dir == Direction::Row) == horizontal;

	float32 content = 0.0f;

	if (n.Content == ContentType::Text)
	{
		content = horizontal ? (n.Wrap ? 0.0f : n.TextW) : n.TextH;
	}

	int32 flowChildren = 0;
	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		const Node& child = m_Nodes[static_cast<size_t>(c)];
		if (child.Style.Floating)
		{
			continue;
		}

		const float32 childSize = horizontal ? child.W : child.H;
		content = mainAxis ? content + childSize : std::max(content, childSize);
		++flowChildren;
	}

	if (mainAxis && flowChildren > 1)
	{
		content += n.Style.Gap * static_cast<float32>(flowChildren - 1);
	}

	const float32 padding = horizontal ? n.Style.Pad.Horizontal() : n.Style.Pad.Vertical();
	float32 result = content + padding;

	if (size.Mode == SizeMode::Fixed)
	{
		result = MainSize(size);
	}

	result = std::clamp(result, size.Min, size.Max);
	(horizontal ? n.W : n.H) = result;
}

void Context::GrowSize(int32 index, bool horizontal)
{
	Node& n = m_Nodes[static_cast<size_t>(index)];
	const bool mainAxis = (n.Style.Dir == Direction::Row) == horizontal;
	const float32 inner = std::max(0.0f, (horizontal ? n.W - n.Style.Pad.Horizontal() : n.H - n.Style.Pad.Vertical()));

	auto sizeOf = [horizontal](Node& child) -> float32& { return horizontal ? child.W : child.H; };
	auto specOf = [horizontal](const Node& child) -> const Size& { return horizontal ? child.Style.Width : child.Style.Height; };

	if (mainAxis)
	{
		float32 used = 0.0f;
		float32 totalWeight = 0.0f;
		int32 flowChildren = 0;

		for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
		{
			Node& child = m_Nodes[static_cast<size_t>(c)];
			const Size& spec = specOf(child);

			if (child.Style.Floating)
			{
				if (spec.Mode == SizeMode::Percent) sizeOf(child) = std::clamp(spec.Value * inner, spec.Min, spec.Max);
				else if (spec.Mode == SizeMode::Grow) sizeOf(child) = std::clamp(inner, spec.Min, spec.Max);
				continue;
			}

			if (spec.Mode == SizeMode::Percent)
			{
				sizeOf(child) = std::clamp(spec.Value * inner, spec.Min, spec.Max);
			}
			if (spec.Mode == SizeMode::Grow)
			{
				totalWeight += std::max(spec.Value, 0.0001f);
			}

			used += sizeOf(child);
			++flowChildren;
		}

		if (flowChildren > 1)
		{
			used += n.Style.Gap * static_cast<float32>(flowChildren - 1);
		}

		const float32 remaining = inner - used;
		if (remaining > 0.0f && totalWeight > 0.0f)
		{
			for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
			{
				Node& child = m_Nodes[static_cast<size_t>(c)];
				const Size& spec = specOf(child);
				if (!child.Style.Floating && spec.Mode == SizeMode::Grow)
				{
					sizeOf(child) = std::clamp(sizeOf(child) + remaining * std::max(spec.Value, 0.0001f) / totalWeight, spec.Min, spec.Max);
				}
			}
		}
	}
	else
	{
		for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
		{
			Node& child = m_Nodes[static_cast<size_t>(c)];
			const Size& spec = specOf(child);

			const bool stretch = !child.Style.Floating && n.Style.CrossAlign == Align::Stretch && spec.Mode == SizeMode::Fit;
			if (spec.Mode == SizeMode::Grow || stretch)
			{
				sizeOf(child) = std::clamp(inner, spec.Min, spec.Max);
			}
			else if (spec.Mode == SizeMode::Percent)
			{
				sizeOf(child) = std::clamp(spec.Value * inner, spec.Min, spec.Max);
			}
		}
	}

	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		GrowSize(c, horizontal);
	}
}

void Context::ComputeTextHeights(int32 index)
{
	Node& n = m_Nodes[static_cast<size_t>(index)];

	if (n.Content == ContentType::Text && n.Wrap && m_Font)
	{
		n.TextH = m_Font->MeasureText(GetText(n), n.FontSize, std::max(1.0f, n.W)).Y;
	}

	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		ComputeTextHeights(c);
	}
}

void Context::Position(int32 index, float32 x, float32 y, const Rect& clip)
{
	Node& n = m_Nodes[static_cast<size_t>(index)];
	n.X = x;
	n.Y = y;
	n.Clip = clip;

	WidgetState* state = nullptr;
	if (n.Id != 0)
	{
		state = &State(n.Id);
		state->Bounds = { x, y, n.W, n.H };
		state->VisibleBounds = state->Bounds.Intersect(clip);
	}

	const BoxStyle& s = n.Style;
	const float32 innerX = x + s.Pad.Left;
	const float32 innerY = y + s.Pad.Top;
	const float32 innerW = std::max(0.0f, n.W - s.Pad.Horizontal());
	const float32 innerH = std::max(0.0f, n.H - s.Pad.Vertical());

	Rect childClip = clip;
	if (s.ClipChildren || s.ScrollY)
	{
		childClip = clip.Intersect({ x, y, n.W, n.H });
	}

	const bool row = s.Dir == Direction::Row;
	const float32 innerMain = row ? innerW : innerH;
	const float32 innerCross = row ? innerH : innerW;

	float32 totalMain = 0.0f;
	float32 maxCross = 0.0f;
	int32 flowChildren = 0;
	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		const Node& child = m_Nodes[static_cast<size_t>(c)];
		if (child.Style.Floating) continue;
		totalMain += row ? child.W : child.H;
		maxCross = std::max(maxCross, row ? child.H : child.W);
		++flowChildren;
	}
	if (flowChildren > 1)
	{
		totalMain += s.Gap * static_cast<float32>(flowChildren - 1);
	}

	const float32 freeSpace = innerMain - totalMain;
	float32 cursor = 0.0f;
	float32 extraGap = 0.0f;

	if (freeSpace > 0.0f)
	{
		switch (s.MainJustify)
		{
		case Justify::Center: cursor = freeSpace * 0.5f; break;
		case Justify::End:    cursor = freeSpace; break;
		case Justify::SpaceBetween:
			if (flowChildren > 1) extraGap = freeSpace / static_cast<float32>(flowChildren - 1);
			break;
		default: break;
		}
	}

	// Scrolling.
	float32 scroll = 0.0f;
	if (s.ScrollY && state)
	{
		const float32 contentHeight = row ? maxCross : totalMain;
		state->MaxScroll = std::max(0.0f, contentHeight - innerH);
		state->Scroll = std::clamp(state->Scroll, 0.0f, state->MaxScroll);
		scroll = state->Scroll;
		n.ContentHeight = contentHeight;
	}

	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		Node& child = m_Nodes[static_cast<size_t>(c)];

		if (child.Style.Floating)
		{
			const float32 px = innerX + child.Style.Anchor.X * innerW - child.Style.Pivot.X * child.W + child.Style.Offset.X;
			const float32 py = innerY + child.Style.Anchor.Y * innerH - child.Style.Pivot.Y * child.H + child.Style.Offset.Y;
			Position(c, px, py, childClip);
			continue;
		}

		const float32 childMain = row ? child.W : child.H;
		const float32 childCross = row ? child.H : child.W;

		float32 crossOffset = 0.0f;
		switch (s.CrossAlign)
		{
		case Align::Center: crossOffset = (innerCross - childCross) * 0.5f; break;
		case Align::End:    crossOffset = innerCross - childCross; break;
		default: break;
		}

		if (row)
		{
			Position(c, innerX + cursor, innerY + crossOffset - scroll, childClip);
		}
		else
		{
			Position(c, innerX + crossOffset, innerY + cursor - scroll, childClip);
		}

		cursor += childMain + s.Gap + extraGap;
	}
}

// ------------------------------------------------------------------------------------------------
// Hover + drawing
// ------------------------------------------------------------------------------------------------

void Context::ResolveHover()
{
	const WidgetID previousHot = m_HotId;
	m_HotId = 0;
	m_HoveredRootId = 0;
	m_ScrollTarget = 0;
	m_MouseOverUI = false;

	const Vec2 mouse = m_Input.MousePosition;

	// Iterative pre-order walk; later nodes are drawn on top, so they win.
	std::vector<int32> stack;

	for (const Root& root : m_Roots)
	{
		const Node& rootNode = m_Nodes[static_cast<size_t>(root.Node)];
		const bool isScreen = root.Node == m_ScreenRoot;

		if (!isScreen && Rect{ rootNode.X, rootNode.Y, rootNode.W, rootNode.H }.Contains(mouse))
		{
			// A window on top hides everything below it.
			m_HotId = 0;
			m_ScrollTarget = 0;
			m_HoveredRootId = rootNode.Id;
			m_MouseOverUI = true;
		}

		stack.clear();
		stack.push_back(root.Node);

		while (!stack.empty())
		{
			const int32 index = stack.back();
			stack.pop_back();
			const Node& n = m_Nodes[static_cast<size_t>(index)];

			const Rect visible = Rect{ n.X, n.Y, n.W, n.H }.Intersect(n.Clip);
			if (visible.Contains(mouse))
			{
				if (n.Interactive && n.Id != 0)
				{
					m_HotId = n.Id;
				}
				if (n.Style.ScrollY && n.Id != 0)
				{
					m_ScrollTarget = n.Id;
				}
				if (n.Style.MouseHole)
				{
					m_MouseOverUI = false;
				}
				else if (n.Interactive || (n.Style.Background.IsVisible() && index != m_ScreenRoot))
				{
					m_MouseOverUI = true;
				}
			}

			// Push children in reverse so the first child is processed first.
			std::vector<int32> children;
			for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
			{
				children.push_back(c);
			}
			for (auto it = children.rbegin(); it != children.rend(); ++it)
			{
				stack.push_back(*it);
			}
		}
	}

	(void)previousHot;
	if (m_HotId != m_HoverTrackId) m_HoverTrackId = 0;   // the tooltip delay starts again next time
}

void Context::Draw(int32 index)
{
	const Node& n = m_Nodes[static_cast<size_t>(index)];
	const BoxStyle& s = n.Style;
	const Rect rect{ n.X, n.Y, n.W, n.H };

	const bool visible = rect.Intersect(n.Clip).W > 0.0f && rect.Intersect(n.Clip).H > 0.0f;

	if (visible)
	{
		if (s.DropShadow.Tint.IsVisible())
		{
			m_DrawList.AddShadow(rect, s.Radius, s.DropShadow);
		}

		m_DrawList.AddRect(rect, s.Background, s.Radius, s.BorderWidth, s.BorderColor);

		if (n.Content == ContentType::Image)
		{
			m_DrawList.AddImage(rect, n.Texture, Color(), n.ImageRadius, { 0, 0 }, { 1, 1 }, n.LiveImage);
		}
		else if (n.Content == ContentType::Icon)
		{
			m_DrawList.AddIcon(rect, static_cast<UI::Icon>(n.Texture), n.TextColor, std::max(1.4f, n.W * 0.13f));
		}
		else if (n.Content == ContentType::Line)
		{
			m_DrawList.AddLine({ n.X + n.LineFrom.X, n.Y + n.LineFrom.Y }, { n.X + n.LineTo.X, n.Y + n.LineTo.Y }, n.LineWidth, n.TextColor);
		}
		else if (n.Content == ContentType::Text && m_Font)
		{
			m_DrawList.AddText(*m_Font, GetText(n), { n.X, n.Y }, n.FontSize, n.TextColor, n.Wrap ? n.W + 0.5f : 0.0f);
		}
	}

	const bool clips = s.ClipChildren || s.ScrollY;
	if (clips)
	{
		m_DrawList.PushClip(rect);
	}

	for (int32 c = n.FirstChild; c >= 0; c = m_Nodes[static_cast<size_t>(c)].Next)
	{
		Draw(c);
	}

	// Scroll bar indicator.
	if (s.ScrollY && n.Id != 0)
	{
		auto it = m_States.find(n.Id);
		if (it != m_States.end() && it->second.MaxScroll > 0.5f && n.ContentHeight > 0.0f)
		{
			const float32 innerH = n.H - s.Pad.Vertical();
			const float32 thumb = std::max(24.0f, innerH * innerH / n.ContentHeight);
			const float32 y = n.Y + s.Pad.Top + (it->second.Scroll / it->second.MaxScroll) * (innerH - thumb);
			m_DrawList.AddRect({ n.X + n.W - 7.0f, y, 4.0f, thumb }, m_Theme.TextDim.WithAlpha(0.5f), 2.0f);
		}
	}

	if (clips)
	{
		m_DrawList.PopClip();
	}
}
