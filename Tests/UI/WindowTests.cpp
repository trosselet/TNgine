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
}
