#ifndef UI_CONTEXT_H__INCLUDED
#define UI_CONTEXT_H__INCLUDED

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "DrawList.h"
#include "Font.h"
#include "Theme.h"
#include "UITypes.h"

namespace TNgine::UI
{
	using WidgetID = uint64;

	// Keys the UI reacts to (the platform layer maps its own key codes to these).
	enum class KeyCode : uint8
	{
		None,
		Left, Right, Up, Down,
		Home, End,
		Backspace, Delete,
		Enter, Escape, Tab, Space,
		A, C, V, X
	};

	struct KeyEvent
	{
		KeyCode Key = KeyCode::None;
		bool Shift = false;
		bool Ctrl = false;   // Cmd on macOS
	};

	// Input for one frame, in UI units (window coordinates / UI scale).
	struct FrameInput
	{
		Vec2 DisplaySize;          // UI units
		float32 Scale = 1.0f;      // UI units -> framebuffer pixels
		float32 DeltaTime = 1.0f / 60.0f;

		Vec2 MousePosition;        // UI units
		bool MouseDown[3] = {};    // left, right, middle
		float32 MouseWheel = 0.0f;
		bool MouseAvailable = true; // false when another UI layer owns the mouse

		// Keyboard, in the order it happened this frame (key repeats included).
		std::vector<KeyEvent> Keys;
		std::vector<uint32> Characters;   // Unicode code points typed
		bool KeyboardAvailable = true;    // false when another UI layer owns the keyboard

		// A gamepad's moves this frame (pressed now): the D-pad or a stick pushed, A, B.
		enum NavigationButton { NavUp, NavDown, NavLeft, NavRight, NavActivate, NavCancel, NavCount };
		bool Navigation[NavCount] = {};
	};

	struct InputTextOptions
	{
		std::string_view Placeholder;
		Size Width = Size::Grow();
		size_t MaxLength = 0;             // in characters, 0 = unlimited
		bool Password = false;
		// More than 1: several lines, this many shown (it scrolls beyond). Enter starts a line,
		// Ctrl+Enter is done; Up / Down go from line to line, Home / End to its ends.
		int Lines = 1;
	};

	struct WindowOptions
	{
		Vec2 Position = { 40.0f, 60.0f };   // initial position
		float32 Width = 320.0f;
		float32 MaxHeight = 0.0f;           // > 0: content scrolls beyond this height
		bool Movable = true;
		bool Resizable = true;              // grip in the bottom-right corner (double-click: back to the default size)
	};

	struct ButtonOptions
	{
		Size Width = Size::Fit();
		bool Primary = false;               // accent coloured
		float32 Height = 0.0f;              // 0 = Theme::WidgetHeight
		bool AlignLeft = false;             // list rows, menus
		bool Dim = false;                   // dimmed text (disabled-looking items, inactive entities)
		UI::Icon Icon = UI::Icon::None;     // drawn before the label (alone when the label shows nothing)
		UI::Icon TrailIcon = UI::Icon::None;   // drawn after the label, at the right edge (drop-downs)
		bool Flat = false;                  // nothing behind it until the mouse is over it (toolbars, menu bars, rows)
		float32 IconSize = 0.0f;            // 0: from the theme's text
		Color IconColor = { 0.0f, 0.0f, 0.0f, 0.0f };   // unseen: the text's colour
		Color TextColor = { 0.0f, 0.0f, 0.0f, 0.0f };   // unseen: the theme's
		float32 Padding = -1.0f;            // left and right of the content (< 0: the usual)
	};

	// The mouse cursor the UI asks for this frame (the application shows it).
	enum class CursorKind : uint8
	{
		Arrow,
		Hand,        // clickable
		Text,        // text field
		ResizeEW,    // vertical splitter, number field dragged horizontally
		ResizeNS,    // horizontal splitter
		ResizeNWSE,  // window corner grip
	};

	// Something being dragged with the mouse (Context::BeginDragSource / AcceptDrop).
	struct DragPayload
	{
		std::string Type;    // what it is ("asset", "entity", ...): targets accept the types they know
		std::string Data;    // e.g. a path or an id
		std::string Label;   // shown next to the cursor
	};

	struct Interaction
	{
		bool Hovered = false;
		bool Held = false;
		bool Pressed = false;   // went down this frame
		bool Clicked = false;   // released over the widget
	};

	// Engine UI context. Immediate-style API, retained layout and state:
	//
	//   if (ui.BeginWindow("Settings")) {
	//       ui.Label("Volume");
	//       ui.SliderFloat("Master", volume, 0.0f, 1.0f);
	//       ui.BeginRow();
	//       if (ui.Button("Apply", { .Primary = true })) Apply();
	//       ui.Button("Cancel");
	//       ui.EndRow();
	//       ui.EndWindow();
	//   }
	//
	// Calls build a tree of boxes; EndFrame() runs a flex layout (fit / fixed / grow /
	// percent sizes, padding, gap, alignment, wrapping text, scrolling, floating boxes),
	// then emits a DrawList. Interaction uses the previous frame's layout, so widget
	// functions can return their result immediately.
	class Context
	{
	public:
		Context();

		void SetFont(Font* font) { m_Font = font; }
		Font* GetFont() const { return m_Font; }
		Theme& GetTheme() { return m_Theme; }
		void SetTheme(const Theme& theme) { m_Theme = theme; }

		void BeginFrame(const FrameInput& input);
		void EndFrame();

		const DrawList& GetDrawList() const { return m_DrawList; }

		// True when the mouse is over the UI (or dragging a widget): gameplay should ignore it.
		bool WantsMouse() const { return m_MouseOverUI || m_ActiveId != 0; }

		// True while a text field has focus: gameplay / shortcuts should ignore the keyboard.
		bool WantsKeyboard() const { return m_FocusId != 0; }

		// Clipboard access for copy / paste (set by the platform layer).
		std::function<std::string()> GetClipboardText;
		std::function<void(const std::string&)> SetClipboardText;

		// ---- Containers ----
		void BeginBox(std::string_view id, const BoxStyle& style);
		void EndBox();
		// A box that reacts to the mouse like a button, with any content inside (tiles, cards).
		// Close it with EndBox(); BeginDragSource() after it makes it draggable.
		Interaction BeginButtonBox(std::string_view id, const BoxStyle& style);
		// Hover / press state of a widget, before it is built this frame (to pick its style).
		Interaction PeekInteraction(std::string_view id) const;
		void BeginRow(float32 gap = -1.0f, Align crossAlign = Align::Center);
		void EndRow() { EndBox(); }
		void BeginColumn(float32 gap = -1.0f);
		void EndColumn() { EndBox(); }

		// A box over everything (windows included), at its Offset on the screen: drop zones, guides.
		void BeginOverlay(std::string_view id, const BoxStyle& style);
		void EndOverlay();
		// Draggable window. Call EndWindow() only when it returns true.
		bool BeginWindow(std::string_view title, bool* open = nullptr, const WindowOptions& options = {});
		void EndWindow();

		// Window placement as laid out last frame (false: never shown).
		bool GetWindowRect(std::string_view title, Rect& out) const;
		void SetWindowPosition(std::string_view title, Vec2 position);
		// Docking: the window whose title bar is being dragged now, and the one let go of this frame
		// (empty: none).
		const std::string& GetDraggedWindow() const { return m_WindowDragFrame == m_Frame ? m_DraggedWindow : m_NoWindow; }
		const std::string& GetDroppedWindow() const { return m_WindowDropFrame == m_Frame ? m_DroppedWindow : m_NoWindow; }

		// Positions and sizes of every window, as text (one line per window), to keep the layout
		// between runs: SaveLayout() on exit, LoadLayout() before the first frame. Windows that are
		// not in the text keep their WindowOptions; unknown lines are ignored.
		std::string SaveLayout() const;
		void LoadLayout(std::string_view text);
		// Every window back to its WindowOptions (position and size).
		void ResetLayout();

		// ---- Widgets ----
		void Text(std::string_view text, float32 size, const Color& color);
		void Label(std::string_view text);
		void LabelColored(std::string_view text, const Color& color);
		void LabelDim(std::string_view text);
		void Heading(std::string_view text);
		void TextWrapped(std::string_view text);
		bool Button(std::string_view label, const ButtonOptions& options = {});
		bool Checkbox(std::string_view label, bool& value);
		bool Toggle(std::string_view label, bool& value);
		bool SliderFloat(std::string_view label, float32& value, float32 min, float32 max, const char* format = "%.2f");
		// Editor-style number field: drag horizontally to change the value (speed per UI unit).
		// min >= max: unbounded.
		bool DragFloat(std::string_view label, float32& value, float32 speed = 0.01f, float32 min = 0.0f, float32 max = 0.0f, const char* format = "%.2f");
		// Three fields (X / Y / Z, colour-coded) on one row: positions, rotations, scales.
		bool DragFloat3(std::string_view label, float32 values[3], float32 speed = 0.01f, const char* format = "%.2f");
		// A row of one's own, as the fields' above: the name in its column, then what is added until
		// EndProperty() (a drop-down, a slot, several buttons).
		void BeginProperty(std::string_view label) { OpenProperty(label); }
		void EndProperty() { EndBox(); }
		void ProgressBar(float32 fraction, std::string_view overlay = {});

		// Single-line text field. Returns true when `value` changed this frame.
		// IsLastItemSubmitted() is true on the frame Enter was pressed in it.
		bool InputText(std::string_view label, std::string& value, const InputTextOptions& options = {});
		// live: the texture is redrawn every frame (a viewport, a game view); kept out of the UI cache.
		void Image(uint32 texture, Vec2 size, float32 radius = 0.0f, bool live = false);
		// A vector icon (UI::Icon) in a size x size box.
		void Symbol(UI::Icon icon, float32 size, const Color& color);
		// A line between two points of the current box (from its content's top left), under what is
		// added after it; nothing moves for it (graphs, diagrams).
		void Line(Vec2 from, Vec2 to, float32 width, const Color& color);
		void Separator();
		void Spacer(Size width, Size height);

		// Thin bar between two panels: drag it to change `size` (a panel width when vertical,
		// a height otherwise). invert: the panel is after the bar (dragging left / up grows it).
		bool Splitter(std::string_view id, bool vertical, float32& size, float32 min, float32 max, bool invert = false);

		// ---- Drag and drop ----
		// After a widget (button, ...): returns true while that widget is being dragged (pressed,
		// then moved a few units). The payload stays until the mouse button is released.
		bool BeginDragSource(std::string_view type, std::string_view data, std::string_view label);
		const DragPayload* GetDragPayload() const { return m_Drag.Active ? &m_Drag.Payload : nullptr; }
		bool IsDragging(std::string_view type) const { return m_Drag.Active && m_Drag.Payload.Type == type; }
		// A drag of `type` is over the box `boxId` (BeginBox id, same ID scope): highlight it.
		bool IsDropHovered(std::string_view boxId, std::string_view type) const;
		// The mouse was released over the box `boxId` with a payload of `type` this frame.
		bool AcceptDrop(std::string_view boxId, std::string_view type, DragPayload* out = nullptr);
		// A drag of `type` let go of where no target took it, in the previous frame (once), and where.
		bool TakeUnclaimedDrop(std::string_view type, DragPayload* out = nullptr, Vec2* where = nullptr);

		// Where a BeginBox(id) box was laid out last frame (same ID scope). False: not seen yet.
		bool GetBoxRect(std::string_view id, Rect& out) const;
		// The part of a box that was on screen last frame (inside its parents' clips): long lists
		// build only the rows there.
		bool GetBoxVisibleRect(std::string_view id, Rect& out) const;
		Vec2 GetMousePosition() const { return m_Input.MousePosition; }

		// ---- IDs ----
		void PushID(std::string_view id);
		void PushID(int32 id);
		void PopID();

		bool IsLastItemHovered() const { return m_LastItemHovered; }

		// Multi-object editing (Unity's "-" for values that differ): the next field shows a dash
		// instead of its value. mask: bit i for axis i of DragFloat3, bit 0 for single fields.
		// Changing a mixed field starts from the value passed in.
		void SetNextItemMixed(uint32 mask = 1u) { m_NextMixedMask = mask; }
		// Which parts of the last field changed this frame (DragFloat3: bit per axis; others: 1).
		uint32 GetLastChangedMask() const { return m_LastChangedMask; }
		// The dash shown for mixed values.
		const char* MixedText() const;

		// After a widget: shown next to the mouse once it has rested on the widget for a moment.
		void SetTooltip(std::string_view text);
		// Eases a value towards 0 or 1 over a few frames (hover / selection animations), kept by key.
		float32 AnimateTowards(std::string_view key, float32 target);
		CursorKind GetCursor() const { return m_Cursor; }
		// Right button went down over the last widget this frame (context menus).
		bool IsLastItemRightClicked() const { return m_LastItemRightClicked; }
		// Left button released over the last widget twice within 0.35 s (open, rename...).
		bool IsLastItemDoubleClicked() const { return m_LastItemDoubleClicked; }

		// ---- Popups and context menus ----
		//   if (ui.IsLastItemRightClicked()) ui.OpenPopup("entity menu");
		//   if (ui.BeginPopup("entity menu")) { if (ui.MenuItem("Delete", "Del")) ...; ui.EndPopup(); }
		// The popup opens at the mouse, above everything, and closes on a click outside it,
		// on Escape or when a menu item is chosen. One popup is open at a time.
		void OpenPopup(std::string_view id);
		void OpenPopup(std::string_view id, Vec2 position);   // there instead of at the mouse (under a menu bar's item)
		bool IsPopupOpen(std::string_view id) const { return m_OpenPopup != 0 && m_OpenPopup == MakeID(id); }
		bool BeginPopup(std::string_view id);
		void EndPopup();
		bool MenuItem(std::string_view label, std::string_view shortcut = {}, bool enabled = true, UI::Icon icon = UI::Icon::None);
		void MenuSeparator();
		void CloseCurrentPopup() { m_OpenPopup = 0; }
		bool IsLastItemSubmitted() const { return m_LastItemSubmitted; }

		// Gives keyboard focus to a text field by label (e.g. when a menu opens).
		void SetKeyboardFocus(std::string_view label) { m_FocusId = MakeID(label); m_Edit = {}; }
		// Keyboard and gamepad navigation (game menus): Tab / Shift+Tab or the arrows (the D-pad, a
		// stick) go from widget to widget, Enter / Space (A) presses the one with the frame around it,
		// Escape (B) puts the frame away. Off by default: the editor uses its arrows itself.
		void SetNavigation(bool on) { m_Navigation = on; if (!on) m_NavShown = false; }
		bool IsNavigationShown() const { return m_Navigation && m_NavShown; }
		void SetNavigationFocus(std::string_view id) { m_NavId = MakeID(id); m_NavShown = true; m_NavMouse = m_Input.MousePosition; }

	private:
		enum class ContentType : uint8 { None, Text, Image, Icon, Line };

		struct Node
		{
			WidgetID Id = 0;
			int32 Parent = -1;
			int32 FirstChild = -1;
			int32 LastChild = -1;
			int32 Next = -1;

			BoxStyle Style;

			ContentType Content = ContentType::None;
			uint32 TextOffset = 0;
			uint32 TextLength = 0;
			float32 FontSize = 15.0f;
			Color TextColor;
			bool Wrap = false;
			float32 TextW = 0.0f;   // measured (unwrapped width / wrapped height)
			float32 TextH = 0.0f;
			uint32 Texture = 0;
			float32 ImageRadius = 0.0f;
			bool LiveImage = false;
			Vec2 LineFrom, LineTo;   // from the node's corner
			float32 LineWidth = 1.0f;

			bool Interactive = false;

			// Layout results (UI units).
			float32 W = 0.0f, H = 0.0f;
			float32 X = 0.0f, Y = 0.0f;
			float32 ContentHeight = 0.0f;   // children extent, for scrolling
			Rect Clip = { -1e9f, -1e9f, 2e9f, 2e9f };
		};

		struct WidgetState
		{
			Rect Bounds;                 // last frame layout
			Rect VisibleBounds;          // clipped
			float32 HoverT = 0.0f;       // animated 0..1
			float32 ValueT = 0.0f;       // animated (toggles, checkboxes)
			float32 Scroll = 0.0f;
			float32 MaxScroll = 0.0f;
			Vec2 WindowPosition;
			Vec2 WindowSize;             // user size; 0 = from WindowOptions / content
			Vec2 DragRaw;                // move / resize in progress, before snapping
			bool IsWindow = false;       // kept (layout) even while the window is closed
			bool Initialized = false;
			uint64 LastFrame = 0;
			int32 Z = 0;
		};

		struct OpenWindow
		{
			WidgetID Id = 0;
			int32 RootNode = -1;
			int32 ContentNode = -1;
			float32 DefaultWidth = 0.0f;
			bool Resizable = true;
		};

		struct Root
		{
			int32 Node = -1;
			int32 Z = 0;
		};

		// Window snapping: candidate edges (screen and other visible windows) for one axis.
		void CollectSnapEdges(WidgetID self, bool vertical, std::vector<float32>& starts, std::vector<float32>& ends) const;
		float32 SnapEdge(float32 edge, const std::vector<float32>& targets) const;

		// Tree building
		int32 OpenRoot(WidgetID id, const BoxStyle& style, int32 z);
		int32 OpenNode(WidgetID id, const BoxStyle& style);
		void CloseNode();
		int32 AddLeaf(WidgetID id, const BoxStyle& style);
		int32 AddText(std::string_view text, float32 size, const Color& color, bool wrap = false);
		int32 AddIcon(UI::Icon icon, float32 size, const Color& color);
		std::string_view GetText(const Node& node) const { return std::string_view(m_TextArena).substr(node.TextOffset, node.TextLength); }

		// IDs / state
		WidgetID MakeID(std::string_view label) const;
		static std::string_view DisplayText(std::string_view label);
		bool DragField(WidgetID id, float32& value, float32 speed, float32 min, float32 max, const char* format, const Color* axis, bool mixed = false);
		// A property: its name in the theme's label column, its value in the rest. In a row of other
		// widgets: side by side, the name as wide as it is. Close it with CloseNode().
		bool InRow() const;
		Color Readable(const Color& color) const;   // a bright colour chosen for dark panels, on a light theme
		void OpenProperty(std::string_view label);
		WidgetState& State(WidgetID id);
		Interaction Interact(WidgetID id, int32 node);
		float32 Animate(float32 current, float32 target) const;

		// Layout
		void ResolveLayout(int32 root, Vec2 available);
		void FitSize(int32 node, bool horizontal);
		void GrowSize(int32 node, bool horizontal);
		void ComputeTextHeights(int32 node);
		void Position(int32 node, float32 x, float32 y, const Rect& clip);
		void Draw(int32 node);
		void ResolveHover();

	private:
		Font* m_Font = nullptr;
		Theme m_Theme;
		DrawList m_DrawList;
		FrameInput m_Input;
		bool m_PrevMouseDown[3] = {};
		uint64 m_Frame = 0;

		std::vector<Node> m_Nodes;
		std::vector<Root> m_Roots;
		std::vector<OpenWindow> m_WindowStack;   // BeginWindow / EndWindow nesting

		struct DragState
		{
			bool Active = false;
			WidgetID Source = 0;
			DragPayload Payload;
		};
		DragState m_Drag;
		DragPayload m_Unclaimed;
		uint64 m_UnclaimedFrame = 0;
		Vec2 m_UnclaimedAt;
		std::string m_DraggedWindow, m_DroppedWindow;
		const std::string m_NoWindow;
		uint64 m_WindowDragFrame = ~0ull, m_WindowDropFrame = ~0ull;
		WidgetID m_LastItemId = 0;      // last widget that called Interact()
		CursorKind m_Cursor = CursorKind::Arrow;
		WidgetID m_HoverTrackId = 0;    // tooltip delay
		float32 m_HoverStart = 0.0f;
		std::string m_Tooltip;
		uint32 m_NextMixedMask = 0;
		uint32 m_LastChangedMask = 0;
		bool m_LastItemRightClicked = false;
		bool m_LastItemDoubleClicked = false;
		WidgetID m_ItemClickId = 0;     // double-click detection (widgets)
		float32 m_ItemClickTime = -10.0f;
		WidgetID m_OpenPopup = 0;
		Vec2 m_PopupPosition;
		uint64 m_PopupOpenedFrame = 0;
		Vec2 m_PressPosition;           // where the left button went down
		std::vector<int32> m_Stack;
		std::vector<WidgetID> m_IdStack;
		std::string m_TextArena;
		std::unordered_map<WidgetID, WidgetState> m_States;
		int32 m_ScreenRoot = -1;
		int32 m_NextZ = 1;

		WidgetID m_HotId = 0;          // hovered (from last frame layout)
		WidgetID m_ActiveId = 0;       // being pressed / dragged
		WidgetID m_HoveredRootId = 0;
		WidgetID m_ScrollTarget = 0;
		bool m_MouseOverUI = false;
		bool m_LastItemHovered = false;
		bool m_LastItemSubmitted = false;
		Vec2 m_DragLast;

		// ---- Text editing (one focused field at a time) ----
		struct EditState
		{
			size_t Cursor = 0;        // byte offset
			size_t Anchor = 0;        // selection anchor (== Cursor: no selection)
			float32 ScrollX = 0.0f;
			float32 ScrollY = 0.0f;   // several lines
			float32 BlinkTime = 0.0f;
		};

		WidgetID m_FocusId = 0;
		EditState m_Edit;
		// Navigation: the widgets that can be pressed, in order, where they were last frame.
		struct NavItem { WidgetID Id; Rect Bounds; };
		bool m_Navigation = false, m_NavShown = false;
		WidgetID m_NavId = 0, m_NavPressed = 0;
		std::vector<WidgetID> m_NavItems;
		std::vector<NavItem> m_NavLast;
		Vec2 m_NavMouse;
		void Navigate();
		WidgetID m_PreviousTextField = 0;   // for Tab navigation
		WidgetID m_FocusNextAfter = 0;      // Tab pressed in this field: focus the next one
		uint64 m_FocusNextFrame = 0;
		WidgetID m_LastClickId = 0;
		float32 m_LastClickTime = -10.0f;
		float32 m_Time = 0.0f;
	};
}

#endif // !UI_CONTEXT_H__INCLUDED
