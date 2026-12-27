#include <cmath>
#include <format>
#include <unordered_map>

#include "PlayerScript.h"
#include "WorldScript.h"

using namespace TNgine;
using namespace Strates;

// The interface: a sight that fills as a block breaks, the belt standing on the right edge, the bag, the
// place and the hour.
class HudScript final : public StratesScript
{
public:
	void OnUpdate(float dt) override
	{
		GameSession* session = Session();
		if (!session) return;
		if (KeyDown(Key::F3)) m_Details = !m_Details;

		const ItemStack& held = session->GetPlayer().Bag().Held();
		if (held.What != m_LastHeld) { m_LastHeld = held.What; m_NameTime = 1.8f; }
		m_NameTime = std::max(0.0f, m_NameTime - dt);
	}

	void OnGUI(UI::Context& ui) override
	{
		GameSession* session = Session();
		if (!session || Services()->Options.Tour) return;
		const Entity world = Find("Monde");
		if (GetScript<WorldScript>(world)->IsLoading()) { Loading(ui); return; }

		PlayerScript* player = GetScript<PlayerScript>(Find("Joueur"));
		if (player && player->IsBagOpen()) Bag(ui, *session);
		else { m_Carried = -1; Sight(ui, session->GetPlayer().BreakProgress()); }
		Belt(ui, *session);
		Place(ui, *session);
	}

private:
	static constexpr float kSlot = 50.0f;
	static UI::Color Ink() { return UI::Color::Hex(0xFFF3DF); }
	static UI::Color Plum(float alpha) { return UI::Color::Hex(0x2A2036, alpha); }
	static UI::Color Peach() { return UI::Color::Hex(0xFFB27A); }

	static UI::BoxStyle Pinned(float anchorX, float anchorY)
	{
		UI::BoxStyle style;
		style.Floating = true;
		style.Anchor = style.Pivot = { anchorX, anchorY };
		return style;
	}

	void Loading(UI::Context& ui) const
	{
		UI::BoxStyle style = Pinned(0.5f, 0.5f);
		style.Pad = UI::Padding::XY(34.0f, 22.0f);
		style.Radius = 18.0f;
		style.Background = Plum(0.85f);
		style.CrossAlign = UI::Align::Center;
		style.Gap = 6.0f;
		ui.BeginBox("chargement", style);
		ui.Text("Strates", 34.0f, Peach());
		ui.Text("Les couches se déposent...", 16.0f, Ink());
		ui.EndBox();
	}

	// Four short marks around the center: they close in as the block gives way.
	void Sight(UI::Context& ui, float progress) const
	{
		const float gap = 7.0f * (1.0f - progress) + 2.0f;
		const UI::Color color = UI::Color::Lerp(Ink().WithAlpha(0.85f), Peach(), progress);
		const UI::Vec2 offsets[4] = { { -gap - 3.0f, 0 }, { gap + 3.0f, 0 }, { 0, -gap - 3.0f }, { 0, gap + 3.0f } };
		for (int i = 0; i < 4; ++i)
		{
			UI::BoxStyle mark = Pinned(0.5f, 0.5f);
			mark.Offset = offsets[i];
			mark.Width = UI::Size::Fixed(i < 2 ? 6.0f : 2.0f);
			mark.Height = UI::Size::Fixed(i < 2 ? 2.0f : 6.0f);
			mark.Radius = 1.0f;
			mark.Background = color;
			ui.BeginBox(std::format("vise{}", i), mark);
			ui.EndBox();
		}
	}

	std::uint32_t Picture(const Item& item)
	{
		const auto [it, added] = m_Pictures.emplace(item.Id(), 0u);
		if (added)
		{
			constexpr int size = 64;
			it->second = Services()->Renderer->AddPicture(item.Picture(Session()->Tiles(), size), size);
		}
		return it->second;
	}

	UI::BoxStyle SlotStyle(bool chosen) const
	{
		UI::BoxStyle style;
		style.Width = style.Height = UI::Size::Fixed(kSlot);
		style.CrossAlign = UI::Align::Center;
		style.MainJustify = UI::Justify::Center;
		style.Radius = kSlot * 0.5f;   // pebbles, not squares
		style.Background = chosen ? UI::Color::Hex(0x5A4263, 0.95f) : Plum(0.62f);
		style.BorderWidth = chosen ? 2.5f : 1.0f;
		style.BorderColor = chosen ? Peach() : Ink().WithAlpha(0.18f);
		return style;
	}

	void Contents(UI::Context& ui, const ItemStack& stack)
	{
		if (stack.Empty()) return;
		ui.Image(Picture(*stack.What), { 32.0f, 32.0f });
		UI::BoxStyle badge = Pinned(1.0f, 1.0f);
		badge.Pad = UI::Padding::XY(5.0f, 0.0f);
		badge.Radius = 7.0f;
		badge.Background = Plum(0.95f);
		ui.BeginBox("compte", badge);
		ui.Text(std::format("{}", stack.Count), 12.0f, Ink());
		ui.EndBox();
	}

	void Belt(UI::Context& ui, GameSession& session)
	{
		const Inventory& bag = session.GetPlayer().Bag();
		UI::BoxStyle column = Pinned(1.0f, 0.5f);
		column.Gap = 7.0f;
		column.CrossAlign = UI::Align::End;
		ui.BeginBox("ceinture", column);
		for (int i = 0; i < Inventory::kBelt; ++i)
		{
			ui.PushID(i);
			UI::BoxStyle style = SlotStyle(i == bag.Selected());
			ui.BeginBox("galet", style);
			Contents(ui, bag.At(i));
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();

		if (m_NameTime > 0.0f && !bag.Held().Empty())
		{
			UI::BoxStyle name = Pinned(1.0f, 0.5f);
			name.Offset = { -(kSlot + 14.0f), (float(bag.Selected()) - float(Inventory::kBelt - 1) * 0.5f) * (kSlot + 7.0f) };
			name.Pad = UI::Padding::XY(12.0f, 5.0f);
			name.Radius = 12.0f;
			name.Background = Plum(0.8f * std::min(1.0f, m_NameTime * 2.0f));
			ui.BeginBox("nom", name);
			ui.Text(bag.Held().What->Name(), 16.0f, Ink().WithAlpha(std::min(1.0f, m_NameTime * 2.0f)));
			ui.EndBox();
		}
	}

	// Click a stack, then where it goes.
	void Bag(UI::Context& ui, GameSession& session)
	{
		Inventory& bag = session.GetPlayer().Bag();
		UI::BoxStyle panel = Pinned(0.5f, 0.5f);
		panel.Pad = UI::Padding::All(22.0f);
		panel.Gap = 10.0f;
		panel.Radius = 26.0f;
		panel.Background = Plum(0.92f);
		ui.BeginBox("sac", panel);
		ui.Text("Sac", 22.0f, Peach());
		for (int row = 0; row < Inventory::kSlots / Inventory::kBelt; ++row)
		{
			if (row == Inventory::kSlots / Inventory::kBelt - 1) ui.Text("À la ceinture", 14.0f, Ink().WithAlpha(0.7f));
			ui.BeginRow(8.0f);
			for (int i = 0; i < Inventory::kBelt; ++i)
			{
				const int slot = (row + 1) % (Inventory::kSlots / Inventory::kBelt) * Inventory::kBelt + i;   // the belt last
				ui.PushID(slot + 100);
				const bool clicked = ui.BeginButtonBox("galet", SlotStyle(slot == m_Carried)).Clicked;
				Contents(ui, bag.At(slot));
				ui.EndBox();
				if (!bag.At(slot).Empty()) ui.SetTooltip(bag.At(slot).What->Name());
				ui.PopID();
				if (!clicked) continue;
				if (m_Carried < 0) { if (!bag.At(slot).Empty()) m_Carried = slot; }
				else { bag.Swap(m_Carried, slot); m_Carried = -1; }
			}
			ui.EndRow();
		}
		ui.EndBox();
	}

	void Place(UI::Context& ui, GameSession& session) const
	{
		UI::BoxStyle corner = Pinned(0.0f, 1.0f);
		corner.Pad = UI::Padding::XY(14.0f, 8.0f);
		corner.Radius = 14.0f;
		corner.Background = Plum(0.55f);
		corner.Gap = 2.0f;
		ui.BeginBox("lieu", corner);
		ui.Text(session.BiomeName(), 16.0f, Ink());
		ui.Text(std::format("Jour {}, {}", session.Day().Day, session.Day().Clock()), 13.0f, Ink().WithAlpha(0.75f));
		if (m_Details)
		{
			const VoxelStats stats = Services()->Renderer->Stats();
			const glm::vec3 at = session.GetPlayer().GetBody().Position;
			ui.Text(std::format("{:.1f}  {:.1f}  {:.1f}", at.x, at.y, at.z), 13.0f, Ink());
			ui.Text(std::format("{} sections, {} tracés, {} k triangles, {} Mo", stats.Sections, stats.Drawn, stats.Triangles / 1000, stats.Bytes >> 20), 13.0f, Ink());
			ui.Text(std::format("{} tâches en attente", session.Streamer().Waiting()), 13.0f, Ink());
		}
		ui.EndBox();
	}

	std::unordered_map<ItemId, std::uint32_t> m_Pictures;
	const Item* m_LastHeld = nullptr;
	float m_NameTime = 0.0f;
	int m_Carried = -1;
	bool m_Details = false;
};

TNGINE_SCRIPT(HudScript)
