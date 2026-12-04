#include <doctest/doctest.h>

#include <UI/Native/UIContext.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("UI icons")
{
	TEST_CASE("Icon buttons draw vector icons, centred when the label shows nothing")
	{
		UI::Context ui;
		UI::FrameInput input;
		input.DisplaySize = { 800.0f, 600.0f };

		ui.BeginFrame(input);
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		ui.BeginBox("row", row);
		ui.Button("###remove", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close });
		ui.Button("Preset###preset", { .Width = UI::Size::Fixed(160.0f), .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown });
		ui.Symbol(UI::Icon::Search, 12.0f, UI::Color::Hex(0xFFFFFF));
		ui.EndBox();
		ui.EndFrame();

		std::vector<uint32> icons;
		std::vector<float> centersX;
		const auto& vertices = ui.GetDrawList().GetVertices();
		for (size_t v = 0; v + 3 < vertices.size(); v += 4)
		{
			if (vertices[v].Mode != static_cast<uint32>(UI::ShapeMode::Icon)) continue;
			icons.push_back(vertices[v].Texture);
			centersX.push_back((vertices[v].Pos[0] + vertices[v + 2].Pos[0]) * 0.5f);
		}
		REQUIRE(icons.size() == 3);
		CHECK(icons[0] == static_cast<uint32>(UI::Icon::Close));
		CHECK(icons[1] == static_cast<uint32>(UI::Icon::ChevronDown));
		CHECK(icons[2] == static_cast<uint32>(UI::Icon::Search));
		CHECK(Near(centersX[0], 12.0f, 0.75f));          // in the middle of the 24 px button
		CHECK(centersX[1] > 24.0f + 160.0f - 20.0f);     // the drop-down arrow at the right edge
		CHECK(centersX[1] < 24.0f + 160.0f);
	}
}
