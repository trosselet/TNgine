#ifndef UI_CONTEXT_H__INCLUDED
#define UI_CONTEXT_H__INCLUDED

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

	// Input for one frame, in UI units (window coordinates / UI scale).
	struct FrameInput
	{
		Vec2 DisplaySize;          // UI units
		float32 Scale = 1.0f;      // UI units -> framebuffer pixels
		float32 DeltaTime = 1.0f / 60.0f;

		Vec2 MousePosition;        // UI units
		bool MouseDown[3] = {};    // left, right, middle
		float32 MouseWheel = 0.0f;
		bool MouseAvailable = true; // false when another UI layer (ImGui) owns the mouse
	};

	struct WindowOptions
	{
		Vec2 Position = { 40.0f, 60.0f };   // initial position
		float32 Width = 320.0f;
		float32 MaxHeight = 0.0f;           // > 0: content scrolls beyond this height
		bool Movable = true;
	};

	struct ButtonOptions
	{
		Size Width = Size::Fit();
		bool Primary = false;               // accent coloured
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

		// ---- Containers ----
		void BeginBox(std::string_view id, const BoxStyle& style);
		void EndBox();
		void BeginRow(float32 gap = -1.0f, Align crossAlign = Align::Center);
		void EndRow() { EndBox(); }
		void BeginColumn(float32 gap = -1.0f);
		void EndColumn() { EndBox(); }

		// Draggable window. Call EndWindow() only when it returns true.
		bool BeginWindow(std::string_view title, bool* open = nullptr, const WindowOptions& options = {});
		void EndWindow();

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
		void ProgressBar(float32 fraction, std::string_view overlay = {});
		void Image(uint32 texture, Vec2 size, float32 radius = 0.0f);
		void Separator();
		void Spacer(Size width, Size height);

		// ---- IDs ----
		void PushID(std::string_view id);
		void PushID(int32 id);
		void PopID();

		bool IsLastItemHovered() const { return m_LastItemHovered; }

	private:
		enum class ContentType : uint8 { None, Text, Image };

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
			bool Initialized = false;
			uint64 LastFrame = 0;
			int32 Z = 0;
		};

		struct Root
		{
			int32 Node = -1;
			int32 Z = 0;
		};

		// Tree building
		int32 OpenRoot(WidgetID id, const BoxStyle& style, int32 z);
		int32 OpenNode(WidgetID id, const BoxStyle& style);
		void CloseNode();
		int32 AddLeaf(WidgetID id, const BoxStyle& style);
		int32 AddText(std::string_view text, float32 size, const Color& color, bool wrap = false);
		std::string_view GetText(const Node& node) const { return std::string_view(m_TextArena).substr(node.TextOffset, node.TextLength); }

		// IDs / state
		WidgetID MakeID(std::string_view label) const;
		static std::string_view DisplayText(std::string_view label);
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
		Vec2 m_DragLast;
	};
}

#endif // !UI_CONTEXT_H__INCLUDED
