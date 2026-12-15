#include <cmath>

#include <doctest/doctest.h>
#include <glm/glm.hpp>

#include <UI/Native/UIContext.h>

using namespace TNgine;

TEST_SUITE("UI")
{
	TEST_CASE("Lines: a box as long as the line, turned along it, at any scale")
	{
		UI::DrawList list;
		list.Reset(2.0f, { 800, 600 });
		list.AddLine({ 10, 10 }, { 40, 50 }, 4.0f, UI::Color::Hex(0xFFFFFF));   // 50 long
		REQUIRE(list.GetVertices().size() == 4);
		CHECK(list.GetIndices().size() == 6);
		glm::vec2 center(0.0f);
		for (const UI::UIVertex& v : list.GetVertices())
		{
			center += glm::vec2(v.Pos[0], v.Pos[1]) * 0.25f;
			CHECK(v.Shape[0] == doctest::Approx(54.0f));                        // half of 100 pixels, and the round end
			CHECK(v.Shape[1] == doctest::Approx(4.0f));
			// Local is where the point is along and across the line.
			const glm::vec2 p = glm::vec2(v.Pos[0], v.Pos[1]) - glm::vec2(50, 60);
			CHECK(glm::dot(p, glm::vec2(0.6f, 0.8f)) == doctest::Approx(v.Local[0]).epsilon(0.001));
			CHECK(glm::dot(p, glm::vec2(-0.8f, 0.6f)) == doctest::Approx(v.Local[1]).epsilon(0.001));
		}
		CHECK(center.x == doctest::Approx(50.0f));
		CHECK(center.y == doctest::Approx(60.0f));
		list.AddLine({ 5, 5 }, { 5, 5 }, 3.0f, UI::Color::Hex(0xFFFFFF));       // a dot, not a division by zero
		CHECK(std::isfinite(list.GetVertices().back().Pos[0]));
	}

	TEST_CASE("A graph: boxes dragged on a background that moves too, lines in no one's way")
	{
		UI::Context ui;
		UI::Interaction background, box;
		glm::vec2 at(100.0f, 80.0f);
		bool menuOnBox = false, menuOnBackground = false;
		auto frame = [&](glm::vec2 mouse, bool left, bool right = false)
		{
			UI::FrameInput input;
			input.DisplaySize = { 800, 600 };
			input.MousePosition = { mouse.x, mouse.y };
			input.MouseDown[0] = left;
			input.MouseDown[1] = right;
			ui.BeginFrame(input);
			UI::BoxStyle canvas;
			canvas.Width = UI::Size::Fixed(600);
			canvas.Height = UI::Size::Fixed(400);
			canvas.ClipChildren = true;
			background = ui.BeginButtonBox("canvas", canvas);
			menuOnBackground = ui.IsLastItemRightClicked();
			UI::BoxStyle node;
			node.Floating = true;
			node.Offset = { at.x, at.y };
			node.Width = UI::Size::Fixed(100);
			node.Height = UI::Size::Fixed(40);
			box = ui.BeginButtonBox("node", node);
			menuOnBox = ui.IsLastItemRightClicked();
			ui.EndBox();
			ui.Line({ 0, 0 }, { 600, 400 }, 2.0f, UI::Color::Hex(0xFFFFFF));   // even over the box
			ui.EndBox();
			ui.EndFrame();
		};
		frame({ 150, 100 }, false);
		UI::Rect canvas;
		REQUIRE(ui.GetBoxRect("canvas", canvas));
		const glm::vec2 origin(canvas.X, canvas.Y), onBox = origin + glm::vec2(150, 100), onBackground = origin + glm::vec2(400, 100);
		frame(onBox, false);
		frame(onBox, true);
		CHECK(box.Pressed);
		CHECK_FALSE(background.Pressed);
		at += glm::vec2(30, 10);
		frame(onBox + glm::vec2(30, 10), true);
		CHECK(box.Held);
		frame(onBox + glm::vec2(300, 10), true);                              // the mouse ran ahead of it: still held
		CHECK(box.Held);
		CHECK_FALSE(background.Held);
		frame(onBox + glm::vec2(30, 10), false);
		frame(onBackground, false);
		frame(onBackground, true);
		CHECK(background.Pressed);
		CHECK_FALSE(box.Pressed);
		frame(onBackground, false);
		frame(onBox + glm::vec2(30, 10), false);
		frame(onBox + glm::vec2(30, 10), false, true);
		CHECK(menuOnBox);
		CHECK_FALSE(menuOnBackground);
	}
}
