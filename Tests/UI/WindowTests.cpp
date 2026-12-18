#include <doctest/doctest.h>

#include <UI/Native/UIContext.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	// Drives a headless UI context (no font, no GPU): one window per frame.
	struct Harness
	{
		UI::Context ui;
		UI::FrameInput input;

		Harness() { input.DisplaySize = { 1280.0f, 720.0f }; }

		void Frame(const UI::WindowOptions& options = {})
		{
			ui.BeginFrame(input);
			if (ui.BeginWindow("Tools", nullptr, options))
			{
				for (int i = 0; i < 4; ++i) ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(30.0f));
				ui.EndWindow();
			}
			ui.EndFrame();
		}

		UI::Rect Rect()
		{
			UI::Rect rect;
			REQUIRE(ui.GetWindowRect("Tools", rect));
			return rect;
		}
	};
}

TEST_SUITE("UI windows")
{
	TEST_CASE("Docking needs: which window is dragged and let go of, a tab let go of nowhere and where")
	{
		Harness h;
		UI::WindowOptions options;
		options.Position = { 100.0f, 80.0f };
		h.Frame(options);
		h.Frame(options);
		CHECK(h.ui.GetDraggedWindow().empty());
		h.input.MousePosition = { 150.0f, 90.0f };   // on its title bar
		h.Frame(options);
		h.input.MouseDown[0] = true;
		h.Frame(options);
		h.input.MousePosition = { 300.0f, 200.0f };
		h.Frame(options);
		CHECK(h.ui.GetDraggedWindow() == "Tools");
		h.input.MouseDown[0] = false;
		h.Frame(options);
		CHECK(h.ui.GetDroppedWindow() == "Tools");
		CHECK(h.ui.GetDraggedWindow().empty());
		h.Frame(options);
		CHECK(h.ui.GetDroppedWindow().empty());
		h.ui.SetWindowPosition("Tools", { 500.0f, 400.0f });
		h.Frame(options);
		h.Frame(options);
		CHECK(Near(h.Rect().X, 500.0f));

		// A tab dragged and let go of where nothing takes it.
		auto frame = [&]
		{
			h.ui.BeginFrame(h.input);
			h.ui.BeginButtonBox("##tab", { .Width = UI::Size::Fixed(80.0f), .Height = UI::Size::Fixed(20.0f) });
			h.ui.BeginDragSource("panel", "Profiler", "Profiler");
			h.ui.EndBox();
			h.ui.EndFrame();
		};
		h.input.MousePosition = { 10.0f, 10.0f };
		frame();
		h.input.MouseDown[0] = true;
		frame();
		h.input.MousePosition = { 400.0f, 300.0f };
		frame();
		frame();
		h.input.MouseDown[0] = false;
		frame();
		h.input.MousePosition = { 0.0f, 0.0f };      // (the mouse went away since)
		h.ui.BeginFrame(h.input);
		UI::DragPayload payload;
		UI::Vec2 where;
		CHECK(h.ui.TakeUnclaimedDrop("panel", &payload, &where));
		CHECK(payload.Data == "Profiler");
		CHECK(Near(where.X, 400.0f));
		CHECK_FALSE(h.ui.TakeUnclaimedDrop("panel"));
		h.ui.EndFrame();
	}

	TEST_CASE("Text on several lines: Enter breaks, Up / Down keep the column, Home / End on the line, Ctrl+Enter is done")
	{
		Harness h;
		std::string text = "first\nsecond line\nend";
		bool submitted = false;
		auto frame = [&](std::vector<UI::KeyEvent> keys = {}, std::vector<uint32> characters = {})
		{
			h.input.Keys = std::move(keys);
			h.input.Characters = std::move(characters);
			h.ui.BeginFrame(h.input);
			h.ui.InputText("###notes", text, { .Lines = 4 });
			submitted = submitted || h.ui.IsLastItemSubmitted();
			h.ui.EndFrame();
		};
		h.ui.SetKeyboardFocus("###notes");
		frame();
		using K = UI::KeyCode;
		auto key = [](K code, bool shift = false, bool ctrl = false) { return UI::KeyEvent{ code, shift, ctrl }; };
		frame({ key(K::Home, false, true), key(K::Right), key(K::Right), key(K::Down) }, {});   // column 2 of the second line
		frame({}, { 'X' });
		CHECK(text == "first\nseXcond line\nend");
		frame({ key(K::Down) }, { 'Y' });                       // the third line is shorter (3): its end
		CHECK(text == "first\nseXcond line\nendY");
		frame({ key(K::End), key(K::Enter) }, { 'Z' });
		CHECK(text == "first\nseXcond line\nendY\nZ");
		frame({ key(K::Up), key(K::Home), key(K::End, true) }, {});   // select the third line
		frame({ key(K::Backspace) }, {});
		CHECK(text == "first\nseXcond line\n\nZ");
		CHECK_FALSE(submitted);
		frame({ key(K::Enter, false, true) }, {});
		CHECK(submitted);
		CHECK(text == "first\nseXcond line\n\nZ");

		// One line: Enter is done, a pasted line break goes.
		std::string single = "ab";
		h.ui.SetClipboardText = [](std::string_view) {};
		h.ui.GetClipboardText = [] { return std::string("c\nd"); };
		h.ui.SetKeyboardFocus("###single");
		auto one = [&](std::vector<UI::KeyEvent> keys)
		{
			h.input.Keys = std::move(keys);
			h.input.Characters.clear();
			h.ui.BeginFrame(h.input);
			h.ui.InputText("###single", single);
			h.ui.EndFrame();
		};
		one({});
		one({ key(K::End), key(K::V, false, true) });
		CHECK(single == "abcd");
	}

	TEST_CASE("Navigation: Tab goes in order, arrows go the way they point, Enter or the pad presses, Escape leaves")
	{
		Harness h;
		h.ui.SetNavigation(true);
		std::string pressed;
		auto frame = [&](std::vector<UI::KeyEvent> keys = {}, int pad = -1)
		{
			h.input.Keys = std::move(keys);
			for (bool& b : h.input.Navigation) b = false;
			if (pad >= 0) h.input.Navigation[pad] = true;
			h.ui.BeginFrame(h.input);
			// Two rows of two: Play Options / Credits Quit.
			h.ui.BeginColumn();
			const char* names[2][2] = { { "Play", "Options" }, { "Credits", "Quit" } };
			for (const auto& row : names)
			{
				h.ui.BeginRow();
				for (const char* name : row) if (h.ui.Button(name, { .Width = UI::Size::Fixed(100.0f) })) pressed = name;
				h.ui.EndRow();
			}
			h.ui.EndColumn();
			h.ui.EndFrame();
		};
		using K = UI::KeyCode;
		frame();
		frame();
		CHECK_FALSE(h.ui.IsNavigationShown());
		frame({ { K::Down } });                 // the first move shows the frame, on the first one
		CHECK(h.ui.IsNavigationShown());
		frame({ { K::Enter } });
		CHECK(pressed == "Play");
		frame({ { K::Right } });
		frame({ { K::Down } });
		frame({ { K::Space } });
		CHECK(pressed == "Quit");
		frame({}, UI::FrameInput::NavLeft);     // the D-pad
		frame({}, UI::FrameInput::NavActivate);
		CHECK(pressed == "Credits");
		frame({ { K::Tab } });                  // the next in order (Quit), then around to the first
		frame({ { K::Tab } });
		frame({ { K::Enter } });
		CHECK(pressed == "Play");
		frame({ { K::Tab, true } });            // Shift+Tab: back
		frame({ { K::Enter } });
		CHECK(pressed == "Quit");
		frame({ { K::Escape } });
		CHECK_FALSE(h.ui.IsNavigationShown());
		pressed.clear();
		frame({ { K::Enter } });                // without the frame, Enter is the game's
		CHECK(pressed.empty());
		CHECK(h.input.Keys.size() == 1);

		h.ui.SetNavigation(false);              // off (the editor): the arrows are left alone
		frame({ { K::Down }, { K::Enter } });
		CHECK(pressed.empty());
	}

	TEST_CASE("A view of the scene gets the mouse, even inside a panel with a background")
	{
		Harness h;
		auto frame = [&](UI::Vec2 mouse)
		{
			h.input.MousePosition = mouse;
			h.ui.BeginFrame(h.input);
			UI::BoxStyle panel;
			panel.Width = UI::Size::Fixed(800.0f);
			panel.Height = UI::Size::Fixed(400.0f);
			panel.Pad = UI::Padding::All(50.0f);
			panel.Background = UI::Color(0.1f, 0.1f, 0.1f, 1.0f);
			h.ui.BeginBox("##panel", panel);
			UI::BoxStyle view;
			view.Width = UI::Size::Grow();
			view.Height = UI::Size::Grow();
			view.MouseHole = true;
			h.ui.BeginBox("##view", view);
			h.ui.Button("Tool", { .Width = UI::Size::Fixed(100.0f), .Height = 24.0f });
			h.ui.EndBox();
			h.ui.EndBox();
			h.ui.EndFrame();
			return h.ui.WantsMouse();
		};
		CHECK(frame({ 20.0f, 20.0f }));          // the panel around it
		CHECK_FALSE(frame({ 400.0f, 250.0f }));  // the view
		CHECK(frame({ 60.0f, 60.0f }));          // a button over the view
		CHECK_FALSE(frame({ 900.0f, 600.0f }));  // nothing there
	}

	TEST_CASE("Windows resize from the corner grip and keep a minimum size")
	{
		Harness h;
		UI::WindowOptions options;
		options.Position = { 100.0f, 80.0f };
		options.Width = 300.0f;
		h.Frame(options);
		h.Frame(options);
		const UI::Rect before = h.Rect();
		CHECK(Near(before.W, 300.0f));

		// Hover the grip (bottom-right corner), press, drag by (+60, +50), release.
		h.input.MousePosition = { before.X + before.W - 4.0f, before.Y + before.H - 4.0f };
		h.Frame(options);
		h.input.MouseDown[0] = true;
		h.Frame(options);
		h.input.MousePosition = h.input.MousePosition + UI::Vec2{ 60.0f, 50.0f };
		h.Frame(options);
		h.input.MouseDown[0] = false;
		h.Frame(options);

		const UI::Rect after = h.Rect();
		CHECK(Near(after.W, before.W + 60.0f, 0.5f));
		CHECK(Near(after.H, before.H + 50.0f, 0.5f));
		CHECK(Near(after.X, before.X));   // resizing does not move the window
		CHECK(Near(after.Y, before.Y));

		// Dragging far up-left stops at the minimum size.
		h.input.MousePosition = { after.X + after.W - 4.0f, after.Y + after.H - 4.0f };
		h.Frame(options);
		h.input.MouseDown[0] = true;
		h.Frame(options);
		h.input.MousePosition = h.input.MousePosition - UI::Vec2{ 1000.0f, 1000.0f };
		h.Frame(options);
		h.input.MouseDown[0] = false;
		h.Frame(options);
		CHECK(h.Rect().W >= 180.0f);
		CHECK(h.Rect().H > 40.0f);
	}

	TEST_CASE("Window layout saves and loads (positions and sizes)")
	{
		Harness first;
		UI::WindowOptions options;
		options.Position = { 50.0f, 60.0f };
		first.Frame(options);
		first.Frame(options);

		// Move it by dragging the title bar.
		const UI::Rect start = first.Rect();
		first.input.MousePosition = { start.X + 40.0f, start.Y + 10.0f };
		first.Frame(options);
		first.input.MouseDown[0] = true;
		first.Frame(options);
		first.input.MousePosition = first.input.MousePosition + UI::Vec2{ 200.0f, 100.0f };
		first.Frame(options);
		first.input.MouseDown[0] = false;
		first.Frame(options);
		const UI::Rect moved = first.Rect();
		CHECK(Near(moved.X, start.X + 200.0f, 0.5f));

		const std::string layout = first.ui.SaveLayout();
		CHECK_FALSE(layout.empty());

		// A new context (next run): the window comes back where it was, not at options.Position.
		Harness second;
		second.ui.LoadLayout("garbage line\n" + layout);
		second.Frame(options);
		second.Frame(options);
		CHECK(Near(second.Rect().X, moved.X, 0.5f));
		CHECK(Near(second.Rect().Y, moved.Y, 0.5f));
		CHECK(second.ui.SaveLayout() == layout);

		// A smaller display pulls the title bar back on screen.
		Harness small;
		small.input.DisplaySize = { 200.0f, 150.0f };
		small.ui.LoadLayout(layout);
		small.Frame(options);
		small.Frame(options);
		CHECK(small.Rect().X <= 200.0f - 40.0f);
	}

	TEST_CASE("Moved windows snap to the screen edges and to other windows")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 1280.0f, 720.0f };
		UI::WindowOptions left, right;
		left.Position = { 100.0f, 100.0f };
		left.Width = 300.0f;
		right.Position = { 700.0f, 300.0f };
		right.Width = 250.0f;

		auto frame = [&]()
		{
			ui.BeginFrame(input);
			if (ui.BeginWindow("Left", nullptr, left)) { ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(120.0f)); ui.EndWindow(); }
			if (ui.BeginWindow("Right", nullptr, right)) { ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(80.0f)); ui.EndWindow(); }
			ui.EndFrame();
		};
		auto rect = [&](const char* title) { UI::Rect r; REQUIRE(ui.GetWindowRect(title, r)); return r; };
		auto drag = [&](UI::Vec2 from, std::initializer_list<UI::Vec2> moves)
		{
			input.MousePosition = from;
			frame();
			input.MouseDown[0] = true;
			frame();
			for (UI::Vec2 move : moves) { input.MousePosition = input.MousePosition + move; frame(); }
			input.MouseDown[0] = false;
			frame();
		};
		frame();
		frame();

		const float gap = UI::Theme().WindowSnapGap;
		const UI::Rect a = rect("Left");

		// Drag "Right" by its title bar so its left edge lands 5 units past "Left"'s right edge + gap:
		// it snaps side by side, and its top aligns with "Left"'s top (4 units away).
		UI::Rect b = rect("Right");
		const UI::Vec2 grab = { b.X + 30.0f, b.Y + 10.0f };
		const UI::Vec2 target = { a.X + a.W + gap + 5.0f, a.Y + 4.0f };
		drag(grab, { { (target.X - b.X) * 0.5f, (target.Y - b.Y) * 0.5f }, { (target.X - b.X) * 0.5f, (target.Y - b.Y) * 0.5f } });
		b = rect("Right");
		CHECK(Near(b.X, a.X + a.W + gap, 0.01f));
		CHECK(Near(b.Y, a.Y, 0.01f));

		// Further than the threshold: it follows the mouse again, and small steps add up.
		drag({ b.X + 30.0f, b.Y + 10.0f }, { { 4.0f, 0.0f }, { 4.0f, 0.0f }, { 4.0f, 0.0f }, { 4.0f, 0.0f }, { 4.0f, 0.0f } });
		CHECK(Near(rect("Right").X, a.X + a.W + gap + 20.0f, 0.01f));

		// The screen's left edge (keeping the gap).
		const UI::Rect l = rect("Left");
		drag({ l.X + 30.0f, l.Y + 10.0f }, { { -(l.X - 3.0f), 0.0f } });
		CHECK(Near(rect("Left").X, gap, 0.01f));
	}

	TEST_CASE("Drag and drop between boxes, splitters")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 800.0f, 600.0f };
		float panel = 200.0f;
		std::string dropped;
		bool sourceDragging = false;

		// A source tile on the left, a drop target on the right, a splitter between them.
		auto frame = [&]()
		{
			ui.BeginFrame(input);
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Width = UI::Size::Fixed(800.0f);
			row.Height = UI::Size::Fixed(300.0f);
			ui.BeginBox("row", row);
			UI::BoxStyle tile;
			tile.Width = UI::Size::Fixed(panel);
			tile.Height = UI::Size::Fixed(100.0f);
			ui.BeginButtonBox("tile", tile);
			ui.EndBox();
			sourceDragging = ui.BeginDragSource("asset", "Models://Table/table.gltf", "table");
			ui.Splitter("split", true, panel, 100.0f, 400.0f);
			UI::BoxStyle target;
			target.Width = UI::Size::Fixed(300.0f);
			target.Height = UI::Size::Fixed(300.0f);
			ui.BeginBox("target", target);
			ui.EndBox();
			UI::DragPayload payload;
			if (ui.AcceptDrop("target", "entity")) dropped = "wrong type";
			if (ui.AcceptDrop("target", "asset", &payload)) dropped = payload.Data;
			ui.EndBox();
			ui.EndFrame();
		};
		frame();
		frame();
		UI::Rect targetRect;
		REQUIRE(ui.GetBoxRect("target", targetRect));   // laid out last frame: drops can test against it
		CHECK(Near(targetRect.X, panel + 4.0f));

		// Press on the tile, move a little: still a click, not a drag.
		input.MousePosition = { 50.0f, 50.0f };
		frame();
		input.MouseDown[0] = true;
		frame();
		input.MousePosition = { 52.0f, 51.0f };
		frame();
		CHECK_FALSE(sourceDragging);
		CHECK(ui.GetDragPayload() == nullptr);

		// Further: a drag, with its payload.
		input.MousePosition = { 120.0f, 80.0f };
		frame();
		CHECK(sourceDragging);
		REQUIRE(ui.GetDragPayload() != nullptr);
		CHECK(ui.GetDragPayload()->Label == "table");
		CHECK(ui.WantsMouse());   // the game does not see this mouse

		// Over the target (right of the splitter), release: dropped there, drag over.
		input.MousePosition = { 500.0f, 150.0f };
		frame();
		input.MouseDown[0] = false;
		frame();
		CHECK(dropped == "Models://Table/table.gltf");
		CHECK(ui.GetDragPayload() == nullptr);

		// The splitter (at x = panel .. panel + 6) resizes the panel, within its limits.
		input.MousePosition = { panel + 3.0f, 150.0f };
		frame();
		input.MouseDown[0] = true;
		frame();
		input.MousePosition = input.MousePosition + UI::Vec2{ 50.0f, 0.0f };
		frame();
		CHECK(Near(panel, 250.0f));
		input.MousePosition = input.MousePosition + UI::Vec2{ 500.0f, 0.0f };
		frame();
		CHECK(Near(panel, 400.0f));
		input.MouseDown[0] = false;
		frame();
	}

	TEST_CASE("Context menus, right and double clicks")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 800.0f, 600.0f };
		bool rightClicked = false, doubleClicked = false;
		std::string chosen;

		auto frame = [&]()
		{
			ui.BeginFrame(input);
			UI::BoxStyle item;
			item.Width = UI::Size::Fixed(200.0f);
			item.Height = UI::Size::Fixed(40.0f);
			ui.BeginButtonBox("item", item);
			ui.EndBox();
			rightClicked = ui.IsLastItemRightClicked();
			doubleClicked = ui.IsLastItemDoubleClicked();
			if (rightClicked) ui.OpenPopup("menu");
			if (ui.BeginPopup("menu"))
			{
				if (ui.MenuItem("Rename")) chosen = "Rename";
				if (ui.MenuItem("Delete", "Del")) chosen = "Delete";
				if (ui.MenuItem("Disabled", {}, false)) chosen = "Disabled";
				ui.EndPopup();
			}
			ui.EndFrame();
		};
		auto press = [&](int button, bool down) { input.MouseDown[button] = down; frame(); };
		frame();
		frame();

		// Double click (two clicks within 0.35 s).
		input.MousePosition = { 50.0f, 20.0f };
		frame();
		press(0, true); press(0, false);
		CHECK_FALSE(doubleClicked);
		press(0, true); press(0, false);
		CHECK(doubleClicked);

		// Right click opens the menu at the mouse.
		press(1, true);
		CHECK(rightClicked);
		press(1, false);
		frame();
		CHECK(ui.IsPopupOpen("menu"));

		// Menu rows are 28 high from the popup's top (5 padding): click the second one.
		UI::Rect menu;
		REQUIRE(ui.GetBoxRect("menu", menu));
		CHECK(Near(menu.X, 50.0f));   // at the mouse
		input.MousePosition = { menu.X + 20.0f, menu.Y + 5.0f + 28.0f + 1.0f + 14.0f };
		frame();
		press(0, true); press(0, false);
		CHECK(chosen == "Delete");
		CHECK_FALSE(ui.IsPopupOpen("menu"));   // an item closes it

		// Reopen; a click outside closes it without choosing.
		chosen.clear();
		input.MousePosition = { 50.0f, 20.0f };
		frame();
		press(1, true); press(1, false); frame();
		REQUIRE(ui.IsPopupOpen("menu"));
		input.MousePosition = { 700.0f, 500.0f };
		frame();
		press(0, true); press(0, false);
		CHECK_FALSE(ui.IsPopupOpen("menu"));
		CHECK(chosen.empty());
	}

	TEST_CASE("Tooltips after a short rest, cursor shapes, hover peeking")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 800.0f, 600.0f };
		input.DeltaTime = 0.1f;
		float panel = 200.0f;
		UI::Interaction peeked;

		auto frame = [&]()
		{
			ui.BeginFrame(input);
			peeked = ui.PeekInteraction("tile");
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Width = UI::Size::Fixed(800.0f);
			row.Height = UI::Size::Fixed(200.0f);
			ui.BeginBox("row", row);
			UI::BoxStyle tile;
			tile.Width = UI::Size::Fixed(panel);
			tile.Height = UI::Size::Fixed(100.0f);
			ui.BeginButtonBox("tile", tile);
			ui.EndBox();
			ui.SetTooltip("Table\nModels://Table/table.gltf");
			ui.Splitter("split", true, panel, 100.0f, 400.0f);
			ui.EndBox();
			ui.EndFrame();
		};
		frame();
		frame();

		// Over the tile: a hand cursor at once, the tooltip only after ~0.45 s.
		input.MousePosition = { 50.0f, 50.0f };
		frame();
		frame();
		CHECK(peeked.Hovered);
		CHECK(ui.GetCursor() == UI::CursorKind::Hand);
		UI::Rect tip;
		CHECK_FALSE(ui.GetBoxRect("##tooltip", tip));
		for (int i = 0; i < 6; ++i) frame();
		REQUIRE(ui.GetBoxRect("##tooltip", tip));
		CHECK(tip.X > 50.0f);   // next to the cursor
		CHECK(tip.H > 0.0f);

		// Over the splitter: a resize cursor; the tooltip is gone.
		input.MousePosition = { panel + 3.0f, 50.0f };
		frame();
		frame();
		CHECK(ui.GetCursor() == UI::CursorKind::ResizeEW);
		CHECK_FALSE(peeked.Hovered);

		// Nowhere: the arrow.
		input.MousePosition = { 700.0f, 500.0f };
		frame();
		frame();
		CHECK(ui.GetCursor() == UI::CursorKind::Arrow);

		// Eased values climb towards their target.
		const float a = ui.AnimateTowards("fade", 1.0f);
		const float b = ui.AnimateTowards("fade", 1.0f);
		CHECK(a > 0.0f);
		CHECK(b > a);
		CHECK(b <= 1.0f);
	}

	TEST_CASE("Mixed values: dash display, per-axis change mask, mixed checkbox")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 800.0f, 600.0f };
		float position[3] = { 1.0f, 2.0f, 3.0f };
		bool flag = false;
		uint32 changedMask = 0;
		bool checkboxChanged = false;

		auto frame = [&]()
		{
			ui.BeginFrame(input);
			UI::BoxStyle column;
			column.Dir = UI::Direction::Column;
			column.Width = UI::Size::Fixed(600.0f);
			ui.BeginBox("column", column);
			ui.SetNextItemMixed(0b010);   // Y differs between the objects
			changedMask = ui.DragFloat3("Position", position, 0.1f) ? ui.GetLastChangedMask() : 0u;
			ui.SetNextItemMixed();
			checkboxChanged = ui.Checkbox("Cast shadows", flag);
			ui.EndBox();
			ui.EndFrame();
		};
		frame();
		frame();
		CHECK(changedMask == 0u);

		// The Y field is the second of three after the label: drag it to the right.
		// (The name in its column, then three equal fields share the rest of the 600-unit row.)
		const float names = 600.0f * ui.GetTheme().LabelWidth + 6.0f, fieldWidth = (600.0f - names) / 3.0f;
		input.MousePosition = { names + fieldWidth * 1.5f, 13.0f };
		frame();
		input.MouseDown[0] = true;
		frame();
		input.MousePosition = input.MousePosition + UI::Vec2{ 10.0f, 0.0f };
		frame();
		CHECK(changedMask == 0b010u);              // only Y changed
		CHECK(position[0] == 1.0f);
		CHECK(position[1] == doctest::Approx(3.0f));   // 2 + 10 x 0.1
		CHECK(position[2] == 3.0f);
		input.MouseDown[0] = false;
		frame();

		// A mixed checkbox: one click turns it on (for every object).
		UI::Rect box;
		REQUIRE(ui.GetBoxRect("Cast shadows", box));   // a widget's id gives its last layout too
		input.MousePosition = { box.X + 5.0f, box.Y + box.H * 0.5f };
		frame();
		input.MouseDown[0] = true;
		frame();
		input.MouseDown[0] = false;
		frame();
		CHECK(checkboxChanged);
		CHECK(flag);
	}
}
