#include <algorithm>
#include <array>
#include <optional>
#include <cmath>
#include <format>
#include <functional>
#include <unordered_map>

#include <Game/Items/Tempering.h>
#include <Game/Items/Rune.h>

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
		m_NextList -= dt;
	}

	void OnGUI(UI::Context& ui) override
	{
		GameSession* session = Session();
		if (!session || Services()->Options.Tour) return;
		const Entity world = Find("Monde");
		if (GetScript<WorldScript>(world)->IsLoading())
		{
			// Every picture now: making one while playing would be felt.
			for (std::size_t id = 0; id < session->Items().Count(); ++id) Picture(session->Items().Get(ItemId(id)));
			Loading(ui);
			return;
		}

		PlayerScript* player = GetScript<PlayerScript>(Find("Joueur"));
		if (player && player->IsTalentsOpen()) { player->SetTyping(false); Gifts(ui, *session); Tidings(ui, *session); return; }
		else if (player && player->IsBagOpen())
		{
			UI::BoxStyle table = Pinned(0.5f, 0.5f);
			table.Dir = UI::Direction::Row;
			table.Gap = 12.0f;
			ui.BeginBox("table", table);
			StorageNetwork* network = player->OpenStation() == Station::Network ? &session->NetworkAt(player->OpenedAt()) : nullptr;
			Inventory* shelf = player->OpenStation() == Station::Shelf || player->OpenStation() == Station::Trough ? &session->ShelfAt(player->OpenedAt()) : nullptr;
			std::function<void(int)> send;   // where a click in the bag puts a stack
			if (shelf) send = [&](int slot) { session->GetPlayer().Bag().Hand(slot, *shelf); };
			else if (network && network->HasCore() && !m_Making) send = [&](int slot) { network->Store(session->GetPlayer().Bag(), slot); m_NextList = 0.0f; };
			Bag(ui, *session, send);
			if (shelf) Shelf(ui, *session, *shelf, player->OpenStation() == Station::Trough ? "Trough" : "Chest");
			else if (player->OpenStation() == Station::Errand) Talk(ui, *session);
			else if (player->OpenStation() == Station::Temper) Temper(ui, *session);
			else if (player->OpenStation() == Station::Note) Note(ui, *session, *player);
			else if (player->OpenStation() == Station::Way) Ways(ui, *session, *player);
			else if (network) Network(ui, *session, *network);
			else
			{
				const Station at = player->OpenStation();
				const bool reaches = at == Station::Press || at == Station::Hearth || at == Station::Still || at == Station::Pot;
				Workshop(ui, *session, at, reaches ? &session->NetworkAt(player->OpenedAt()) : nullptr);
			}
			ui.EndBox();
			player->SetTyping((network || player->OpenStation() == Station::Note || player->OpenStation() == Station::Way) && ui.WantsKeyboard());
		}
		else
		{
			m_Carried = -1;
			if (player) player->SetTyping(false);
			if (player && player->IsJournalOpen())   // alone: it takes the whole view
			{
				Goals(ui, *session, player->Chapter());
				Tidings(ui, *session);
				return;
			}
			m_NextList = 0.0f;
			m_Chosen = nullptr;
			Sight(ui, std::max(session->GetPlayer().BreakProgress(), session->GetPlayer().Drawn()));
			Hit(ui, *session);
			m_Writing = false;
			if (const BlockHit& target = session->GetPlayer().Target(); target.Hit) Read(ui, session->NoteAt(target.Block));
			Belt(ui, *session);
			if (player && player->IsMapOpen()) Map(ui, *session);
		}
		if (!session->GetPlayer().Flying && !(player && player->IsBagOpen())) Health(ui, session->GetPlayer().Health());
		Drunk(ui, *session);
		Duties(ui, *session);
		Fainted(ui, session->SinceFainted());
		Tidings(ui, *session);
		Place(ui, *session);
	}

private:
	static constexpr float kSlot = 48.0f;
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
		ui.Text("The layers are settling...", 16.0f, Ink());
		ui.EndBox();
	}

	// Four short marks around the center: they close in as the block gives way.
	// Four dots around the sight when a blow lands; wider and red when it was the last one.
	void Hit(UI::Context& ui, const GameSession& session) const
	{
		const float age = session.SinceHit() / 0.22f;
		if (age >= 1.0f) return;
		const float far = 8.0f + (session.HitFell() ? 8.0f : 4.0f) * age;
		for (int i = 0; i < 4; ++i)
		{
			UI::BoxStyle dot = Pinned(0.5f, 0.5f);
			dot.Offset = { i % 2 ? far : -far, i / 2 ? far : -far };
			dot.Width = dot.Height = UI::Size::Fixed(session.HitFell() ? 5.0f : 3.5f);
			dot.Radius = 2.0f;
			dot.Background = (session.HitFell() ? UI::Color::Hex(0xFF6A6A) : Ink()).WithAlpha(1.0f - age);
			ui.PushID(i);
			ui.BeginBox("touche", dot);
			ui.EndBox();
			ui.PopID();
		}
	}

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
		if (stack.Set)
		{
			const glm::vec3& color = stack.Set->Color();
			UI::BoxStyle set = Pinned(1.0f, 0.0f);
			set.Width = set.Height = UI::Size::Fixed(11.0f);
			set.Radius = 3.0f;
			set.BorderWidth = 1.5f;
			set.BorderColor = Plum(0.95f);
			set.Background = UI::Color(color.r, color.g, color.b, 1.0f);
			ui.BeginBox("rune", set);
			ui.EndBox();
		}
		if (stack.What->Lifetime() > 0) { Wear(ui, stack); return; }
		if (const auto dot = stack.What->Dot(stack.Wear))
		{
			UI::BoxStyle paint = Pinned(1.0f, 1.0f);
			paint.Width = paint.Height = UI::Size::Fixed(14.0f);
			paint.Radius = 7.0f;
			paint.BorderWidth = 1.5f;
			paint.BorderColor = Ink();
			paint.Background = UI::Color(dot->r, dot->g, dot->b, 1.0f);
			ui.BeginBox("teinte", paint);
			ui.EndBox();
			return;
		}
		UI::BoxStyle badge = Pinned(1.0f, 1.0f);
		badge.Pad = UI::Padding::XY(5.0f, 0.0f);
		badge.Radius = 7.0f;
		badge.Background = Plum(0.95f);
		ui.BeginBox("compte", badge);
		ui.Text(std::format("{}", stack.Count), 12.0f, Ink());
		ui.EndBox();
	}

	// What is left of a tool: a line that shortens and reddens.
	void Wear(UI::Context& ui, const ItemStack& stack) const
	{
		if (stack.Wear == 0) return;
		const float left = 1.0f - float(stack.Wear) / float(stack.Lifetime());
		UI::BoxStyle line = Pinned(0.5f, 1.0f);
		line.Offset = { 0.0f, -5.0f };
		line.Width = UI::Size::Fixed(4.0f + 26.0f * left);
		line.Height = UI::Size::Fixed(3.0f);
		line.Radius = 1.5f;
		line.Background = UI::Color::Lerp(UI::Color::Hex(0xE9562F), UI::Color::Hex(0x7FE0B0), left);
		ui.BeginBox("usure", line);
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
			ui.Text(TitleOf(bag.Held()), 16.0f, Ink().WithAlpha(std::min(1.0f, m_NameTime * 2.0f)));
			ui.EndBox();
		}
	}

	// Click a stack, then where it goes; with chests open, a click puts it there.
	void Bag(UI::Context& ui, GameSession& session, const std::function<void(int)>& send)
	{
		Inventory& bag = session.GetPlayer().Bag();
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::All(16.0f);
		panel.Gap = 9.0f;
		panel.Radius = 26.0f;
		panel.Background = Plum(0.92f);
		ui.BeginBox("sac", panel);
		Person(ui, session);
		for (int row = 0; row < Inventory::kSlots / Inventory::kBelt; ++row)
		{
			if (row == Inventory::kSlots / Inventory::kBelt - 1) ui.Text("On the belt", 14.0f, Ink().WithAlpha(0.7f));
			ui.BeginRow(8.0f);
			for (int i = 0; i < Inventory::kBelt; ++i)
			{
				const int slot = (row + 1) % (Inventory::kSlots / Inventory::kBelt) * Inventory::kBelt + i;   // the belt last
				ui.PushID(slot + 100);
				const bool clicked = ui.BeginButtonBox("galet", SlotStyle(slot == m_Carried)).Clicked;
				Contents(ui, bag.At(slot));
				ui.EndBox();
				if (!bag.At(slot).Empty()) ui.SetTooltip(TitleOf(bag.At(slot)));
				ui.PopID();
				if (!clicked) continue;
				if (send) { send(slot); continue; }
				if (m_Carried < 0) { if (!bag.At(slot).Empty()) m_Carried = slot; }
				else { bag.Swap(m_Carried, slot); m_Carried = -1; }
			}
			ui.EndRow();
		}
		ui.EndBox();
	}

	// What is kept on a shelf. A click sends a stack to the other side.
	void Shelf(UI::Context& ui, GameSession& session, Inventory& kept, const char* name)
	{
		constexpr int kAcross = 4;
		constexpr float kSmall = 42.0f;
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::All(16.0f);
		panel.Gap = 6.0f;
		panel.Radius = 26.0f;
		panel.Background = Plum(0.92f);
		ui.BeginBox("rangement", panel);
		ui.Text(name, 20.0f, Peach());
		for (int row = 0; row < Inventory::kSlots / kAcross; ++row)
		{
			ui.BeginRow(6.0f);
			for (int slot = row * kAcross; slot < (row + 1) * kAcross; ++slot)
			{
				ui.PushID(slot + 1200);
				UI::BoxStyle style = SlotStyle(false);
				style.Width = style.Height = UI::Size::Fixed(kSmall);
				style.Radius = kSmall * 0.5f;
				const bool clicked = ui.BeginButtonBox("galet", style).Clicked;
				Contents(ui, kept.At(slot));
				ui.EndBox();
				if (!kept.At(slot).Empty()) ui.SetTooltip(TitleOf(kept.At(slot)));
				ui.PopID();
				if (clicked) kept.Hand(slot, session.GetPlayer().Bag());
			}
			ui.EndRow();
		}
		ui.EndBox();
	}

	// The land already seen, around the player: runs of squares of the same colour.
	void Map(UI::Context& ui, GameSession& session) const
	{
		constexpr int kWide = 44, kHigh = 28;
		constexpr float kSquare = 11.0f;
		const glm::vec3 at = session.GetPlayer().GetBody().Position;
		const int left = Atlas::SquareOf(at.x) - kWide / 2, top = Atlas::SquareOf(at.z) - kHigh / 2;
		UI::BoxStyle panel = Pinned(0.5f, 0.5f);
		panel.Pad = UI::Padding::All(14.0f);
		panel.Radius = 20.0f;
		panel.Gap = 8.0f;
		panel.Background = Plum(0.90f);
		ui.BeginBox("carte", panel);
		UI::BoxStyle land;
		land.Width = UI::Size::Fixed(kSquare * float(kWide));
		land.Height = UI::Size::Fixed(kSquare * float(kHigh));
		ui.BeginBox("terres", land);
		for (int z = 0; z < kHigh; ++z)
		{
			ui.PushID(z + 2000);
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Height = UI::Size::Fixed(kSquare);
			ui.BeginBox("rang", row);
			for (int x = 0; x < kWide;)
			{
				const glm::vec3* color = session.Map().Find(left + x, top + z);
				const int from = x;
				for (++x; x < kWide; ++x)
				{
					const glm::vec3* next = session.Map().Find(left + x, top + z);
					if ((next == nullptr) != (color == nullptr) || (next && *next != *color)) break;
				}
				UI::BoxStyle run;
				run.Width = UI::Size::Fixed(kSquare * float(x - from));
				run.Height = UI::Size::Fixed(kSquare);
				if (color) run.Background = UI::Color{ color->r, color->g, color->b, 1.0f };
				ui.PushID(from);
				ui.BeginBox("terre", run);
				ui.EndBox();
				ui.PopID();
			}
			ui.EndBox();
			ui.PopID();
		}
		const auto mark = [&](const char* id, glm::vec3 where, float size, UI::Color color)
		{
			const float x = (where.x / float(Atlas::kSquare) - float(left)) * kSquare, y = (where.z / float(Atlas::kSquare) - float(top)) * kSquare;
			if (x < 0.0f || y < 0.0f || x > kSquare * float(kWide) || y > kSquare * float(kHigh)) return;
			UI::BoxStyle dot = Pinned(0.0f, 0.0f);
			dot.Offset = { x - size * 0.5f, y - size * 0.5f };
			dot.Width = dot.Height = UI::Size::Fixed(size);
			dot.Radius = size * 0.5f;
			dot.Background = color;
			dot.BorderWidth = 1.5f;
			dot.BorderColor = Plum(1.0f);
			ui.BeginBox(id, dot);
			ui.EndBox();
		};
		if (const auto hamlet = session.NearestHamlet()) mark("hameau", glm::vec3(*hamlet), 10.0f, UI::Color::Hex(0xFFD27A));
		if (session.WhichRealm() == 0)
			for (std::size_t i = 0; i < session.Asked().All().size(); ++i)   // where the errands lead
			{
				const Errands::Taken& taken = session.Asked().All()[i];
				const bool going = taken.What.What == Errand::Kind::Carry && taken.Done == 0;
				ui.PushID(int(i) + 3000);
				if (const auto there = session.HamletIn(going ? taken.What.To : taken.From.Square())) mark("service", glm::vec3(*there), 7.0f, UI::Color::Hex(0x7FE0B0));
				ui.PopID();
			}
		if (const auto site = session.NearestSite(); site && session.Map().Find(Atlas::SquareOf(float(site->Foot.x)), Atlas::SquareOf(float(site->Foot.z)))) mark("ruine", glm::vec3(site->Foot), 10.0f, UI::Color::Hex(0xB59AE0));
		int stone = 0;
		for (const auto& [where, name] : session.Ways())
		{
			ui.PushID(3400 + stone++);
			mark("borne", glm::vec3(where[0], where[1], where[2]), 9.0f, UI::Color::Hex(0x8FF0E0));
			ui.PopID();
		}
		if (session.CampIsHere()) mark("camp", session.Camp(), 10.0f, UI::Color::Hex(0xE9562F));
		const float yaw = session.GetPlayer().Yaw;
		mark("devant", at + glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw)) * 13.0f, 6.0f, Ink());
		mark("moi", at, 11.0f, Ink());
		ui.EndBox();
		ui.Text("North is up. Red: your camp. Amber: the nearest hamlet. Green: your errands. Violet: a great ruin. Blue: Travel Stones.", 13.0f, Ink().WithAlpha(0.75f));
		ui.EndBox();
	}

	// The journal: a chapter at a time (1 to 5, or the wheel), and how to do each thing.
	void Goals(UI::Context& ui, GameSession& session, int shown) const
	{
		const Journal& journal = session.Goals();
		const auto& all = Journal::All();
		UI::BoxStyle panel = Pinned(0.5f, 0.5f);
		panel.Pad = UI::Padding::XY(18.0f, 14.0f);
		panel.Radius = 22.0f;
		panel.Gap = 9.0f;
		panel.Background = Plum(0.93f);
		ui.BeginBox("journal", panel);
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 20.0f;
		ui.BeginBox("chapitres", row);
		for (int chapter = 0; chapter < Journal::kChapters; ++chapter)
		{
			int done = 0, count = 0;
			for (std::size_t i = 0; i < all.size(); ++i) if (all[i].Chapter == chapter) { ++count; done += journal.IsDone(i); }
			ui.Text(std::format("{}  {}  {}/{}", chapter + 1, Journal::ChapterName(chapter), done, count), 15.0f, chapter == shown ? Peach() : Ink().WithAlpha(0.55f));
		}
		ui.EndBox();

		std::vector<std::size_t> goals;
		for (std::size_t i = 0; i < all.size(); ++i) if (all[i].Chapter == shown) goals.push_back(i);
		const std::size_t half = (goals.size() + 1) / 2;
		row.CrossAlign = UI::Align::Start;
		ui.BeginBox("buts", row);
		for (std::size_t side = 0; side < 2; ++side)
		{
			UI::BoxStyle column;
			column.Width = UI::Size::Fixed(385.0f);
			column.Gap = 1.0f;
			ui.PushID(int(side));
			ui.BeginBox("colonne", column);
			for (std::size_t at = side * half; at < std::min(goals.size(), (side + 1) * half); ++at) Aim(ui, journal, goals[at]);
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
		ui.Text("In any order. Each one gives you something. 1 to 5 or the wheel to turn the pages, J to close.", 12.0f, Ink().WithAlpha(0.6f));
		ui.EndBox();
	}

	// A goal of the journal, and how to go about it while it is not done.
	static void Aim(UI::Context& ui, const Journal& journal, std::size_t which)
	{
		const Goal& goal = Journal::All()[which];
		const bool done = journal.IsDone(which);
		const UI::Color color = done ? UI::Color::Hex(0x7FE0B0) : Ink();
		UI::BoxStyle line;
		line.Dir = UI::Direction::Row;
		line.CrossAlign = UI::Align::Center;
		line.Gap = 7.0f;
		ui.PushID(int(which) + 10);
		ui.BeginBox("but", line);
		UI::BoxStyle dot;
		dot.Width = dot.Height = UI::Size::Fixed(9.0f);
		dot.Radius = 4.5f;
		dot.Background = done ? color : Plum(0.6f);
		dot.BorderWidth = 1.0f;
		dot.BorderColor = done ? color : Ink().WithAlpha(0.4f);
		ui.BeginBox("point", dot);
		ui.EndBox();
		ui.Text(goal.Count > 1 && !done ? std::format("{} ({}/{})", goal.Title, journal.Progress(which), goal.Count) : std::string(goal.Title), 13.0f, done ? color.WithAlpha(0.75f) : color);
		ui.EndBox();
		if (!done) ui.Text(std::string("     ") + goal.Hint, 12.0f, Ink().WithAlpha(0.6f));
		ui.PopID();
	}

	// The talents: a column for each calling, two by two. A click takes one.
	void Gifts(UI::Context& ui, GameSession& session)
	{
		const auto& all = Talents::All();
		const Talents& gifts = session.Gifts();
		UI::BoxStyle panel = Pinned(0.5f, 0.5f);
		panel.Pad = UI::Padding::All(18.0f);
		panel.Radius = 26.0f;
		panel.Gap = 10.0f;
		panel.Background = Plum(0.93f);
		ui.BeginBox("talents", panel);
		ui.Text("Talents", 21.0f, Peach());
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 16.0f;
		ui.BeginBox("voies", row);
		for (int i = 0; i < kCallings; ++i)
		{
			const Calling calling = static_cast<Calling>(i);
			UI::BoxStyle column;
			column.Width = UI::Size::Fixed(252.0f);
			column.Gap = 5.0f;
			ui.PushID(i + 5000);
			ui.BeginBox("voie", column);
			ui.Text(std::format("{} {}", Callings::Name(calling), session.Learnt().Rank(calling)), 17.0f, Ink());
			for (std::size_t talent = 0; talent < all.size(); ++talent)
			{
				if (all[talent].Of != calling) continue;
				const bool reached = Talents::Reached(talent, session.Learnt()), has = gifts.Has(talent), can = session.CanTake(talent);
				if (talent % 2 == 0) ui.Text(std::format("Rank {}", all[talent].Rank), 12.0f, reached ? Peach() : Ink().WithAlpha(0.45f));
				UI::BoxStyle card;
				card.Width = UI::Size::Fixed(252.0f);
				card.Pad = UI::Padding::XY(12.0f, 6.0f);
				card.Radius = 11.0f;
				card.Gap = 1.0f;
				card.Background = has ? UI::Color::Hex(0x3F6A5C, 0.95f) : can ? UI::Color::Hex(0x5A4263, 0.95f) : Plum(0.6f);
				card.BorderWidth = 1.0f;
				card.BorderColor = has ? UI::Color::Hex(0x7FE0B0) : can && !gifts.Swaps(talent) ? Peach() : Ink().WithAlpha(0.14f);
				ui.PushID(int(talent));
				const bool clicked = ui.BeginButtonBox("talent", card).Clicked;
				ui.Text(all[talent].Name, 14.0f, Ink().WithAlpha(reached ? 1.0f : 0.5f));
				ui.Text(all[talent].Told, 12.0f, Ink().WithAlpha(reached ? 0.7f : 0.35f));
				ui.EndBox();
				ui.PopID();
				if (clicked) session.Take(talent);
			}
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
		ui.Text("One of each two. Taking the other one later costs an Upgrade Salt. K to close.", 12.0f, Ink().WithAlpha(0.6f));
		ui.EndBox();
	}

	// What the sign one looks at says.
	void Read(UI::Context& ui, const std::string& note) const
	{
		if (note.empty()) return;
		UI::BoxStyle board = Pinned(0.5f, 0.5f);
		board.Offset = { 0.0f, 62.0f };
		board.Pad = UI::Padding::XY(18.0f, 9.0f);
		board.Radius = 12.0f;
		board.Background = Plum(0.82f);
		ui.BeginBox("panneau", board);
		ui.Text(note, 17.0f, Ink());
		ui.EndBox();
	}

	void Note(UI::Context& ui, GameSession& session, PlayerScript& player)
	{
		if (!m_Writing)
		{
			m_Writing = true;
			m_Note = session.NoteAt(player.OpenedAt());
		}
		OpenPanel(ui, "Sign");
		UI::InputTextOptions options;
		options.Placeholder = "Write something...";
		options.Width = UI::Size::Fixed(230.0f);
		options.MaxLength = 60;
		if (ui.InputText("##panneau", m_Note, options)) session.Write(player.OpenedAt(), m_Note);
		const bool done = ui.IsLastItemSubmitted();
		if (Button(ui, "ecrire", "Done", true) || done) player.CloseBag();
		ui.EndBox();
	}

	// A Travel Stone: its name, and the others one can go to, the nearest first.
	void Ways(UI::Context& ui, GameSession& session, PlayerScript& player)
	{
		constexpr int kPerPage = 7;
		const glm::ivec3 here = player.OpenedAt();
		const std::array<int, 3> mine{ here.x, here.y, here.z };
		const auto& ways = session.Ways();
		if (!m_Writing)
		{
			m_Writing = true;
			m_WayPage = 0;
			const auto known = ways.find(mine);
			m_Note = known == ways.end() ? std::string() : known->second;
		}
		OpenPanel(ui, "Travel Stone");
		UI::InputTextOptions options;
		options.Placeholder = "Its name";
		options.Width = UI::Size::Fixed(230.0f);
		options.MaxLength = 22;
		if (ui.InputText("##borne", m_Note, options) && !m_Note.empty()) session.NameWay(here, m_Note);
		struct Way { glm::ivec3 At; std::string Name; float Far; };
		std::vector<Way> others;
		for (const auto& [at, name] : ways)
			if (at != mine) others.push_back({ { at[0], at[1], at[2] }, name, glm::length(glm::vec2(at[0] - here.x, at[2] - here.z)) });
		std::sort(others.begin(), others.end(), [](const Way& a, const Way& b) { return a.Far < b.Far; });
		if (others.empty()) ui.Text("Find another one, or make it.", 13.0f, Ink().WithAlpha(0.8f));
		else ui.Text("Go to, for a little warmth:", 13.0f, Ink().WithAlpha(0.8f));
		const int pages = std::max(1, (int(others.size()) + kPerPage - 1) / kPerPage);
		m_WayPage %= pages;
		std::optional<glm::ivec3> to;
		for (int i = m_WayPage * kPerPage; i < std::min(int(others.size()), (m_WayPage + 1) * kPerPage); ++i)
		{
			ui.PushID(i + 5000);
			const Way& way = others[std::size_t(i)];
			if (Button(ui, "aller", std::format("{}   {:.0f} blocks", way.Name, way.Far).c_str(), true)) to = way.At;
			ui.PopID();
		}
		if (pages > 1 && Button(ui, "suite", std::format("More  {} / {}", m_WayPage + 1, pages).c_str(), true)) ++m_WayPage;
		ui.EndBox();
		if (to && session.TakeWay(*to)) player.CloseBag();
	}

	// Every chest of a storage network at once: what they hold, or what can be made of it.
	void Network(UI::Context& ui, GameSession& session, StorageNetwork& network)
	{
		if (!network.HasCore())
		{
			OpenPanel(ui, "Storage Terminal");
			ui.Text("Nothing answers.", 14.0f, Ink());
			ui.Text("Link a Storage Core with cables.", 13.0f, Ink().WithAlpha(0.8f));
			ui.EndBox();
			return;
		}
		if (m_Making) { Workshop(ui, session, Station::Network, &network); return; }

		constexpr int kAcross = 7, kPerPage = kAcross * 5;
		constexpr float kSmall = 42.0f, kWide = kSmall * kAcross + 6.0f * (kAcross - 1);
		if (m_NextList <= 0.0f) { m_Kept = network.List(m_Search); m_NextList = 0.25f; }
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::All(16.0f);
		panel.Gap = 6.0f;
		panel.Radius = 26.0f;
		panel.Width = UI::Size::Fixed(kWide + 32.0f);
		panel.Background = Plum(0.92f);
		ui.BeginBox("reseau", panel);
		Tabs(ui);
		ui.Text(std::format("{} chests, {} of {} slots used", network.Chests(), network.Used(), network.Slots()), 13.0f, Ink().WithAlpha(0.75f));
		Search(ui, kWide);
		const int pages = std::max(1, (int(m_Kept.size()) + kPerPage - 1) / kPerPage);
		m_KeptPage = std::min(m_KeptPage, pages - 1);
		Inventory& bag = session.GetPlayer().Bag();
		for (int row = 0; row < kPerPage / kAcross; ++row)
		{
			ui.BeginRow(6.0f);
			for (int i = 0; i < kAcross; ++i)
			{
				const std::size_t index = std::size_t(m_KeptPage * kPerPage + row * kAcross + i);
				UI::BoxStyle style = SlotStyle(false);
				style.Width = style.Height = UI::Size::Fixed(kSmall);
				style.Radius = kSmall * 0.5f;
				ui.PushID(row * kAcross + i + 1500);
				const bool clicked = ui.BeginButtonBox("galet", style).Clicked;
				const bool one = ui.IsLastItemRightClicked();
				const ItemStack stack = index < m_Kept.size() ? m_Kept[index].What : ItemStack{};
				Contents(ui, stack);
				ui.EndBox();
				if (!stack.Empty()) ui.SetTooltip(std::format("{} x{}", TitleOf(stack), stack.Count));
				ui.PopID();
				if (!stack.Empty() && (clicked || one)) { network.Withdraw(stack, one ? 1 : stack.What->MaxStack(), bag); m_NextList = 0.0f; }
			}
			ui.EndRow();
		}
		Pages(ui, m_KeptPage, pages);
		if (Button(ui, "ranger", "Store the bag", true))   // the belt stays
		{
			for (int slot = Inventory::kBelt; slot < Inventory::kSlots; ++slot) if (!bag.At(slot).Empty()) network.Store(bag, slot);
			m_NextList = 0.0f;
		}
		ui.Text("Click: a stack. Right click: one.", 12.0f, Ink().WithAlpha(0.6f));
		ui.EndBox();
	}

	void Tabs(UI::Context& ui)
	{
		ui.BeginRow(8.0f);
		for (const bool making : { false, true })
		{
			UI::BoxStyle tab = SlotStyle(making == m_Making);
			tab.Width = UI::Size::Fixed(96.0f);
			tab.Height = UI::Size::Fixed(28.0f);
			tab.Radius = 12.0f;
			ui.PushID(making ? 1701 : 1700);
			if (ui.BeginButtonBox("onglet", tab).Clicked) { m_Making = making; m_NextList = 0.0f; }
			ui.Text(making ? "Craft" : "Storage", 15.0f, Ink());
			ui.EndBox();
			ui.PopID();
		}
		ui.EndRow();
	}

	void Search(UI::Context& ui, float width)
	{
		UI::InputTextOptions options;
		options.Placeholder = "Search...";
		options.Width = UI::Size::Fixed(width);
		options.MaxLength = 24;
		if (ui.InputText("##recherche", m_Search, options)) { m_NextList = 0.0f; m_KeptPage = 0; m_Page = 0; }
	}

	void Pages(UI::Context& ui, int& page, int pages) const
	{
		if (pages < 2) return;
		ui.BeginRow(8.0f);
		for (const int step : { -1, 1 })
		{
			UI::BoxStyle arrow = SlotStyle(false);
			arrow.Width = UI::Size::Fixed(46.0f);
			arrow.Height = UI::Size::Fixed(22.0f);
			arrow.Radius = 11.0f;
			ui.PushID(step + 1801);
			if (ui.BeginButtonBox("page", arrow).Clicked) page = (page + step + pages) % pages;
			ui.Text(step < 0 ? "<" : ">", 13.0f, Ink());
			ui.EndBox();
			ui.PopID();
			if (step < 0) ui.Text(std::format("{} / {}", page + 1, pages), 13.0f, Ink());
		}
		ui.EndRow();
	}

	// What can be made here: the results, then the pile of the chosen one, as it is laid.
	// With a network, or chests around the station, out of what they hold too.
	void Workshop(UI::Context& ui, GameSession& session, Station station, StorageNetwork* network)
	{
		Inventory& bag = session.GetPlayer().Bag();
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::All(16.0f);
		panel.Gap = 8.0f;
		panel.Radius = 26.0f;
		panel.Width = UI::Size::Fixed(262.0f);
		panel.Background = Plum(0.92f);
		ui.BeginBox("atelier", panel);
		const bool terminal = station == Station::Network;
		if (terminal) { Tabs(ui); Search(ui, 230.0f); }
		else ui.Text(station == Station::Press ? "Crafting Table" : station == Station::Hearth ? "Furnace" : station == Station::Still ? "Brewing Pot" : station == Station::Pot ? "Cooking Pot" : station == Station::Trade ? "Trader" : station == Station::Barter ? session.HostName() : "By hand", 20.0f, Peach());
		if (station == Station::Barter)
			if (const int left = session.HostUntilMore(); left > 0) ui.Text(std::format("Another deal after {} more trade{}", left, left > 1 ? "s" : ""), 13.0f, Ink().WithAlpha(0.75f));
		if (!terminal && network && network->Chests() > 0) ui.Text(std::format("With {} chest{} nearby", network->Chests(), network->Chests() > 1 ? "s" : ""), 13.0f, Ink().WithAlpha(0.75f));

		constexpr std::size_t kPerRow = 6;
		constexpr float kSmall = 34.0f;
		std::vector<const Recipe*> recipes = terminal ? network->Recipes(session.Recipes()) : session.Offers(station);
		if (terminal) std::erase_if(recipes, [&](const Recipe* recipe) { return !StorageNetwork::Matches(*recipe->Result, m_Search); });
		const auto can = [&](const Recipe& recipe) { return network ? network->CanMake(recipe, bag) : RecipeBook::CanMake(recipe, bag); };
		if (std::find(recipes.begin(), recipes.end(), m_Chosen) == recipes.end()) m_Chosen = recipes.empty() ? nullptr : recipes.front();
		// Four rows at a time, whatever there is to make.
		constexpr int kPerPage = int(kPerRow) * 4;
		const int pages = std::max(1, (int(recipes.size()) + kPerPage - 1) / kPerPage);
		m_Page = std::min(m_Page, pages - 1);
		const std::size_t end = std::min(recipes.size(), std::size_t((m_Page + 1) * kPerPage));
		for (std::size_t i = std::size_t(m_Page * kPerPage); i < end; ++i)
		{
			if (i % kPerRow == 0) ui.BeginRow(5.0f);
			ui.PushID(int(i) + 500);
			const Recipe& recipe = *recipes[i];
			const bool possible = can(recipe);
			UI::BoxStyle style = SlotStyle(&recipe == m_Chosen);
			style.Width = style.Height = UI::Size::Fixed(kSmall);
			style.Radius = kSmall * 0.5f;
			if (possible && &recipe != m_Chosen) style.BorderColor = UI::Color::Hex(0x7FE0B0);
			if (ui.BeginButtonBox("recette", style).Clicked) m_Chosen = &recipe;
			ui.Image(Picture(*recipe.Result), { 22.0f, 22.0f });
			ui.EndBox();
			ui.SetTooltip(recipe.Result->Name());
			ui.PopID();
			if (i % kPerRow == kPerRow - 1 || i + 1 == end) ui.EndRow();
		}
		Pages(ui, m_Page, pages);

		if (m_Chosen)
		{
			ui.Text(std::format("{} x{}", m_Chosen->Result->Name(), m_Chosen->Count), 15.0f, Ink());
			for (std::size_t i = m_Chosen->Pile.size(); i-- > 0;)   // the top layer first
			{
				const Layer& layer = m_Chosen->Pile[i];
				const int carried = bag.CountOf(*layer.What) + (network ? network->CountOf(*layer.What) : 0);
				UI::BoxStyle bed;
				bed.Dir = UI::Direction::Row;
				bed.CrossAlign = UI::Align::Center;
				bed.Gap = 8.0f;
				bed.Pad = UI::Padding::XY(10.0f, 3.0f);
				bed.Radius = 6.0f;
				bed.Width = UI::Size::Fixed(230.0f);
				bed.Background = carried >= layer.Count ? UI::Color::Hex(0x5A4263, 0.95f) : UI::Color::Hex(0x4A2A34, 0.8f);
				ui.PushID(int(i) + 700);
				ui.BeginBox("couche", bed);
				ui.Image(Picture(*layer.What), { 20.0f, 20.0f });
				ui.Text(std::format("{} {}", layer.Count, layer.What->Name()), 13.0f, Ink());
				ui.Text(std::format("({})", carried), 12.0f, Ink().WithAlpha(0.6f));
				ui.EndBox();
				ui.PopID();
			}
			UI::BoxStyle button = SlotStyle(false);
			button.Width = UI::Size::Fixed(230.0f);
			button.Height = UI::Size::Fixed(32.0f);
			button.Radius = 12.0f;
			const bool possible = can(*m_Chosen);
			button.Background = possible ? UI::Color::Hex(0xC96F4A) : Plum(0.6f);
			if (ui.BeginButtonBox("assembler", button).Clicked)
			{
				if (network) network->Make(*m_Chosen, bag);
				else if (RecipeBook::Make(*m_Chosen, bag) && station == Station::Barter) session.Traded();
			}
			ui.Text(station == Station::Trade || station == Station::Barter ? "Trade" : "Craft", 15.0f, Ink().WithAlpha(possible ? 1.0f : 0.4f));
			ui.EndBox();
		}
		ui.EndBox();
	}

	// What is left of something, as a pile of ten beds: they go from the top.
	void Pile(UI::Context& ui, const char* id, float amount, UI::Color low, UI::Color high) const
	{
		UI::BoxStyle pile;
		pile.Gap = 2.0f;
		pile.CrossAlign = UI::Align::Center;
		ui.BeginBox(id, pile);
		for (int bed = 9; bed >= 0; --bed)
		{
			const float full = std::clamp(amount * 0.1f - float(bed), 0.0f, 1.0f);
			UI::BoxStyle layer;
			layer.Width = UI::Size::Fixed(30.0f - float(bed) * 0.9f + (bed % 2 ? 3.0f : 0.0f));
			layer.Height = UI::Size::Fixed(6.0f);
			layer.Radius = 2.5f;
			layer.Background = UI::Color::Lerp(Plum(0.55f), UI::Color::Lerp(low, high, float(bed) / 9.0f), full);
			ui.PushID(bed);
			ui.BeginBox("lit", layer);
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
	}

	void Health(UI::Context& ui, const Vitals& vitals) const
	{
		if (vitals.Hurting() > 0.0f)
		{
			UI::BoxStyle veil = Pinned(0.5f, 0.5f);
			const glm::vec2 size = Services()->Platform->ViewSize();
			veil.Width = UI::Size::Fixed(size.x);
			veil.Height = UI::Size::Fixed(size.y);
			veil.Background = UI::Color::Hex(0xC23B4E, vitals.Hurting() * 0.18f);
			ui.BeginBox("coup", veil);
			ui.EndBox();
			// A bar on the side the blow came from.
			const glm::vec2 side = Session()->GetPlayer().BlowSide();
			const float share[4] = { -side.x, side.x, side.y, -side.y };
			for (int i = 0; i < 4; ++i)
			{
				if (share[i] < 0.25f) continue;
				const bool upright = i < 2;
				UI::BoxStyle bar = Pinned(i == 0 ? 0.0f : i == 1 ? 1.0f : 0.5f, i == 2 ? 0.0f : i == 3 ? 1.0f : 0.5f);
				bar.Width = UI::Size::Fixed(upright ? 10.0f : size.x * 0.4f);
				bar.Height = UI::Size::Fixed(upright ? size.y * 0.5f : 10.0f);
				bar.Radius = 5.0f;
				bar.Background = UI::Color::Hex(0xFF6A6A, share[i] * vitals.Hurting() * 0.9f);
				ui.PushID(i);
				ui.BeginBox("cote", bar);
				ui.EndBox();
				ui.PopID();
			}
		}
		UI::BoxStyle row = Pinned(0.0f, 1.0f);
		row.Offset = { 4.0f, -62.0f };
		row.Dir = UI::Direction::Row;
		row.CrossAlign = UI::Align::End;
		row.Gap = 10.0f;
		ui.BeginBox("sante", row);
		Pile(ui, "vigueur", vitals.Vigour(), UI::Color::Hex(0xA83A5C), UI::Color::Hex(0xF08AA0));
		Pile(ui, "chaleur", vitals.Warmth(), UI::Color::Hex(0xD9492F), UI::Color::Hex(0xFFD27A));
		if (vitals.Breath() < 99.0f) Pile(ui, "souffle", vitals.Breath(), UI::Color::Hex(0x2E8E9E), UI::Color::Hex(0xBFF1EA));
		ui.EndBox();
	}

	// The frame of what stands beside the bag.
	void OpenPanel(UI::Context& ui, const std::string& title) const
	{
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::All(16.0f);
		panel.Gap = 9.0f;
		panel.Radius = 26.0f;
		panel.Width = UI::Size::Fixed(262.0f);
		panel.Background = Plum(0.92f);
		ui.BeginBox("atelier", panel);
		ui.Text(title, 20.0f, Peach());
	}

	// An item, how many of it, and how many are there.
	void Bed(UI::Context& ui, int id, const Item& item, int count, int carried)   // carried < 0: not said
	{
		UI::BoxStyle bed;
		bed.Dir = UI::Direction::Row;
		bed.CrossAlign = UI::Align::Center;
		bed.Gap = 8.0f;
		bed.Pad = UI::Padding::XY(10.0f, 3.0f);
		bed.Radius = 6.0f;
		bed.Width = UI::Size::Fixed(230.0f);
		bed.Background = carried < 0 || carried >= count ? UI::Color::Hex(0x5A4263, 0.95f) : UI::Color::Hex(0x4A2A34, 0.8f);
		ui.PushID(id);
		ui.BeginBox("couche", bed);
		ui.Image(Picture(item), { 20.0f, 20.0f });
		ui.Text(std::format("{} {}", count, item.Name()), 13.0f, Ink());
		if (carried >= 0) ui.Text(std::format("({})", carried), 12.0f, Ink().WithAlpha(0.6f));
		ui.EndBox();
		ui.PopID();
	}

	bool Button(UI::Context& ui, const char* id, const char* text, bool possible) const
	{
		UI::BoxStyle button = SlotStyle(false);
		button.Width = UI::Size::Fixed(230.0f);
		button.Height = UI::Size::Fixed(32.0f);
		button.Radius = 12.0f;
		button.Background = possible ? UI::Color::Hex(0xC96F4A) : Plum(0.6f);
		const bool clicked = ui.BeginButtonBox(id, button).Clicked;
		ui.Text(text, 15.0f, Ink().WithAlpha(possible ? 1.0f : 0.4f));
		ui.EndBox();
		return clicked && possible;
	}

	// One of the Tierfolk: what it asks, how far that is, and its thanks.
	void Talk(UI::Context& ui, GameSession& session)
	{
		static const char* const greetings[] = { "Mind the step.", "You came from up there?", "The fire is for everyone.", "My roof leaks. Yours too?", "We count beds, not years.", "Quiet day. Good day." };
		const Giver who = session.Talking();
		Errands& errands = session.Asked();
		Inventory& bag = session.GetPlayer().Bag();
		const Errands::Taken* taken = errands.Find(who);
		const Errand errand = errands.AskedBy(who);
		OpenPanel(ui, Errands::NameOf(who) + " of the Tierfolk");
		ui.Text(greetings[std::size_t(who.Who) % std::size(greetings)], 13.0f, Ink().WithAlpha(0.7f));
		ui.Text(session.Describe(errand), 14.0f, Ink());
		if (taken) ui.Text(std::format("{} of {}", errands.Progress(*taken, bag, session.Items()), errand.Count), 13.0f, UI::Color::Hex(0x7FE0B0));
		ui.Text("Reward", 13.0f, Ink().WithAlpha(0.7f));
		for (std::size_t i = 0; i < errand.Thanks.size(); ++i)
			if (const Item* item = session.Items().Find(errand.Thanks[i].Item)) Bed(ui, int(i) + 700, *item, errand.Thanks[i].Count, -1);
		if (!taken)
		{
			const bool room = int(errands.All().size()) < Errands::kMost;
			if (Button(ui, "accepter", room ? "I will do it" : "Three errands already", room)) errands.Take(who);
		}
		else
		{
			const bool done = errands.IsDone(*taken, bag, session.Items());
			if (Button(ui, "rendre", done ? "It is done" : "Not done yet", done)) session.FinishErrand();
			else if (!done && Button(ui, "renoncer", "Give it up", true)) errands.Drop(who);
		}
		ui.EndBox();
	}

	// What is held, tempered once more.
	void Temper(UI::Context& ui, GameSession& session)
	{
		Inventory& bag = session.GetPlayer().Bag();
		const ItemStack held = bag.Held();
		OpenPanel(ui, "Upgrade Stone");
		if (held.Empty() || held.What->Lifetime() == 0)
		{
			ui.Text("Hold a tool or a weapon, then come back.", 13.0f, Ink().WithAlpha(0.8f));
			ui.EndBox();
			return;
		}
		ui.Text(TitleOf(held), 15.0f, Ink());
		if (held.Temper >= Tempering::kMost) ui.Text("It cannot be upgraded any further.", 13.0f, Ink().WithAlpha(0.8f));
		else
		{
			ItemStack after = held;
			++after.Temper;
			ui.Text(std::format("Power {:.0f}% > {:.0f}%", held.Power() * 100.0f, after.Power() * 100.0f), 13.0f, UI::Color::Hex(0x7FE0B0));
			ui.Text(std::format("Lasts {} > {}", held.Lifetime(), after.Lifetime()), 13.0f, UI::Color::Hex(0x7FE0B0));
			const Item& salt = *session.Items().Find(Tempering::Salt());
			const Item& plate = *session.Items().Find(Tempering::Plate());
			Bed(ui, 700, salt, Tempering::Salts(held.Temper), bag.CountOf(salt));
			Bed(ui, 701, plate, Tempering::Plates(held.Temper), bag.CountOf(plate));
			if (Button(ui, "tremper", "Upgrade", Tempering::CanTemper(bag, bag.Selected(), session.Items()))) { Tempering::Do(bag, bag.Selected(), session.Items()); session.Upgraded(); }
		}
		if (held.Set) ui.Text(std::format("{}: {}", held.Set->Name(), held.Set->Told()), 13.0f, Peach());
		const std::vector<const Rune*> runes = Rune::For(bag, bag.Selected());
		for (const Rune* rune : runes)
		{
			const bool chosen = Button(ui, rune->Key().c_str(), std::format("Set the {}", rune->Name()).c_str(), true);
			ui.SetTooltip(rune->Told());
			if (chosen && Rune::Set(bag, bag.Selected(), *rune)) session.Engraved();
		}
		if (runes.empty() && !held.Set && held.What->Kind() != Gear::None) ui.Text("It could hold a rune: they are made at the Crafting Table.", 12.0f, Ink().WithAlpha(0.7f));
		ui.EndBox();
	}

	static std::string TitleOf(const ItemStack& stack)
	{
		std::string title = stack.Temper > 0 ? std::format("{} +{}", stack.What->Name(), stack.Temper) : stack.What->Name();
		if (stack.Set) title += std::format(", {}", stack.Set->Name());
		return title;
	}

	// The errands under way, in a corner.
	void Duties(UI::Context& ui, GameSession& session) const
	{
		const Errands& errands = session.Asked();
		const int next = session.Goals().Next(), waiting = session.Gifts().Waiting(session.Learnt());
		if (errands.All().empty() && next < 0 && waiting == 0) return;
		UI::BoxStyle column = Pinned(0.0f, 0.0f);
		column.Offset = { 0.0f, 36.0f * float(session.GetPlayer().Drunk.All().size()) };
		column.Pad = UI::Padding::XY(12.0f, 7.0f);
		column.Radius = 14.0f;
		column.Gap = 3.0f;
		column.Background = Plum(0.45f);
		ui.BeginBox("services", column);
		if (waiting > 0) ui.Text(waiting > 1 ? std::format("{} talents to choose  [K]", waiting) : std::string("A talent to choose  [K]"), 13.0f, UI::Color::Hex(0x7FE0B0));
		if (next >= 0)
		{
			const Goal& goal = Journal::All()[std::size_t(next)];
			ui.Text(std::format("Next: {}  [J]", goal.Title), 13.0f, Peach());
			if (goal.Chapter == 0) ui.Text(goal.Hint, 12.0f, Ink().WithAlpha(0.75f));   // the first days show the way
		}
		for (const Errands::Taken& taken : errands.All())
		{
			const int progress = errands.Progress(taken, session.GetPlayer().Bag(), session.Items());
			const bool done = progress >= taken.What.Count;
			ui.Text(done ? "Go back to " + Errands::NameOf(taken.From) : taken.What.Count > 1 ? std::format("{} ({})", session.Describe(taken.What), progress) : session.Describe(taken.What), 13.0f, done ? UI::Color::Hex(0x7FE0B0) : Ink().WithAlpha(0.9f));
		}
		ui.EndBox();
	}

	// The brews at work, and for how long.
	void Drunk(UI::Context& ui, GameSession& session)
	{
		if (session.GetPlayer().Drunk.All().empty()) return;
		UI::BoxStyle column = Pinned(0.0f, 0.0f);
		column.Gap = 6.0f;
		ui.BeginBox("breuvages", column);
		for (const Draughts::Draught& one : session.GetPlayer().Drunk.All())
		{
			ui.PushID(int(one.What->Id()) + 2000);
			UI::BoxStyle style;
			style.Dir = UI::Direction::Row;
			style.CrossAlign = UI::Align::Center;
			style.Gap = 8.0f;
			style.Pad = UI::Padding::XY(10.0f, 5.0f);
			style.Radius = 14.0f;
			style.Background = Plum(0.55f);
			ui.BeginBox("breuvage", style);
			ui.Image(Picture(*one.What), { 24.0f, 24.0f });
			const int left = int(std::ceil(one.Left));
			ui.Text(std::format("{}:{:02}", left / 60, left % 60), 14.0f, Ink());
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
	}

	// What was just learnt or found, and the great creature one faces.
	void Tidings(UI::Context& ui, GameSession& session) const
	{
		const CreatureKind* kind = nullptr;
		const Creature* great = session.Creatures().Great(&kind);
		if (!great) great = session.Creatures().Elite(session.GetPlayer().GetBody().Position, 18.0f, &kind);   // or a rare one near by
		const Siege& raid = session.Raid();
		if (raid.On()) great = nullptr;   // the hearth matters more
		if (great || raid.On())
		{
			UI::BoxStyle top = Pinned(0.5f, 0.0f);
			top.CrossAlign = UI::Align::Center;
			top.Gap = 4.0f;
			ui.BeginBox("colosse", top);
			const EliteTrait* trait = great ? great->Elite() : nullptr;
			const std::string what = raid.What() == "hearth" ? "Hearth" : "Front door";
			const float left = raid.On() ? raid.Hearth() : trait ? great->Left() : great->Greatness();
			ui.Text(raid.On() && raid.Wave() == 0 ? what + "   a raid is coming" : raid.On() ? std::format("{}   wave {} of {}   {} left", what, raid.Wave(), Siege::kWaves, raid.Left()) : trait ? trait->Name + ' ' + kind->Name : kind->Name, 18.0f, Peach());
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Gap = 3.0f;
			ui.BeginBox("plaques", row);
			for (int i = 0; i < 20; ++i)   // as many plates as it has left
			{
				UI::BoxStyle plate;
				plate.Width = UI::Size::Fixed(14.0f);
				plate.Height = UI::Size::Fixed(9.0f);
				plate.Radius = 2.0f;
				plate.Background = UI::Color::Lerp(Plum(0.7f), UI::Color::Hex(0xE9764A), std::clamp(left * 20.0f - float(i), 0.0f, 1.0f));
				ui.PushID(i);
				ui.BeginBox("plaque", plate);
				ui.EndBox();
				ui.PopID();
			}
			ui.EndBox();
			ui.EndBox();
		}
		if (session.NoticeAge() < 4.0f && !session.Notice().empty())
		{
			const float alpha = std::min(1.0f, (4.0f - session.NoticeAge()) * 1.5f);
			UI::BoxStyle note = Pinned(0.5f, 0.0f);
			note.Offset = { 0.0f, great || raid.On() ? 52.0f : 8.0f };
			note.Pad = UI::Padding::XY(16.0f, 7.0f);
			note.Radius = 13.0f;
			note.Background = Plum(0.8f * alpha);
			ui.BeginBox("annonce", note);
			ui.Text(session.Notice(), 15.0f, Ink().WithAlpha(alpha));
			ui.EndBox();
		}
	}

	// The place of the wing. A click with one in hand puts it on; a click on the worn one takes it off.
	void WingPlace(UI::Context& ui, Player& player)
	{
		UI::BoxStyle place = SlotStyle(false);
		place.Width = UI::Size::Fixed(58.0f);
		place.Height = UI::Size::Fixed(36.0f);
		const bool clicked = ui.BeginButtonBox("aile", place).Clicked;
		if (!player.Sail.Empty()) ui.Image(Picture(*player.Sail.What), { 28.0f, 28.0f });
		else ui.Text("Wing", 13.0f, Ink().WithAlpha(0.45f));
		ui.EndBox();
		const Wing* worn = player.Sails();
		ui.SetTooltip(worn ? worn->Name() + ": " + worn->Told() : std::string("The place of a wing: hold the jump in the air to fly"));
		if (!clicked) return;
		if (m_Carried >= 0)
		{
			const Item* carried = player.Bag().At(m_Carried).What;
			if (!dynamic_cast<const Wing*>(carried) || carried == worn) return;
			player.Bag().TakeOne(m_Carried);
			if (worn) player.Bag().Add(*worn, 1);   // where the other one was
			player.Sail = { carried, 1, 0 };
			m_Carried = -1;
		}
		else if (worn && player.Bag().Add(*worn, 1) == 0) player.Sail = {};
	}

	// The armour, a place for each part, and what it is worth.
	void Suit(UI::Context& ui, Player& player, const UI::BoxStyle& peg)
	{
		ui.BeginRow(14.0f);
		for (std::size_t i = 0; i < player.Suit.size(); ++i)   // a click takes one off, or puts on the one carried
		{
			ItemStack& worn = player.Suit[i];
			const auto* piece = dynamic_cast<const Armour*>(worn.What);
			ui.PushID(int(i) + 970);
			const bool clicked = ui.BeginButtonBox("armure", peg).Clicked;
			if (piece) ui.Image(Picture(*piece), { 26.0f, 26.0f });
			else ui.Text(Armour::PartName(Armour::Part(i)), 11.0f, Ink().WithAlpha(0.45f));
			ui.EndBox();
			if (piece) ui.SetTooltip(piece->Name() + ". " + piece->Of().Name + " Set: " + piece->Of().Told);
			ui.PopID();
			if (!clicked) continue;
			if (m_Carried >= 0)
			{
				const auto* carried = dynamic_cast<const Armour*>(player.Bag().At(m_Carried).What);
				if (!carried || std::size_t(carried->Goes()) != i || carried == piece) continue;
				player.Bag().TakeOne(m_Carried);
				if (piece) player.Bag().Add(*piece, 1);   // where the other one was
				worn = { carried, 1, 0 };
				m_Carried = -1;
			}
			else if (piece && player.Bag().Add(*piece, 1) == 0) worn = {};
		}
		const ArmourSet* set = Armour::Whole(player.Suit);
		const std::string kept = std::format("Protection {:.0f}%", 100.0f * player.Health().Warding);
		ui.Text(set ? std::format("{}   {} Set: {}", kept, set->Name, set->Told) : kept, 13.0f, Ink());
		ui.EndRow();
	}

	// The three callings and the mantle, over the bag.
	void Person(UI::Context& ui, GameSession& session)
	{
		ui.BeginRow(14.0f);
		UI::BoxStyle peg = SlotStyle(false);
		peg.Width = peg.Height = UI::Size::Fixed(36.0f);
		ui.BeginBox("epaules", peg);
		if (const ItemStack& worn = session.GetPlayer().Worn; !worn.Empty()) ui.Image(Picture(*worn.What), { 26.0f, 26.0f });
		ui.EndBox();
		Player& player = session.GetPlayer();
		WingPlace(ui, player);
		for (std::size_t i = 0; i < player.Trinkets.size(); ++i)   // a click takes one off
		{
			ItemStack& worn = player.Trinkets[i];
			const auto* trinket = dynamic_cast<const Trinket*>(worn.What);
			ui.PushID(int(i) + 950);
			const bool clicked = ui.BeginButtonBox("parure", peg).Clicked;
			if (trinket) ui.Image(Picture(*trinket), { 26.0f, 26.0f });
			ui.EndBox();
			if (trinket) ui.SetTooltip(trinket->Name() + ": " + trinket->Told());
			ui.PopID();
			if (clicked && trinket && player.Bag().Add(*trinket, 1) == 0) worn = {};
		}
		for (int i = 0; i < kCallings; ++i)
		{
			const Calling calling = static_cast<Calling>(i);
			UI::BoxStyle column;
			column.Gap = 3.0f;
			ui.PushID(i + 900);
			ui.BeginBox("voie", column);
			ui.Text(std::format("{} {}", Callings::Name(calling), session.Learnt().Rank(calling)), 13.0f, Ink());
			UI::BoxStyle line;
			line.Width = UI::Size::Fixed(6.0f + 84.0f * session.Learnt().Progress(calling));
			line.Height = UI::Size::Fixed(4.0f);
			line.Radius = 2.0f;
			line.Background = i == 0 ? UI::Color::Hex(0xB59AE0) : i == 1 ? UI::Color::Hex(0xF08AA0) : UI::Color::Hex(0x7FE0B0);
			ui.BeginBox("progres", line);
			ui.EndBox();
			ui.EndBox();
			ui.PopID();
		}
		ui.EndRow();
		Suit(ui, player, peg);
	}

	void Fainted(UI::Context& ui, float since) const
	{
		if (since > 6.0f) return;
		const float alpha = std::min(1.0f, (6.0f - since) * 0.7f);
		UI::BoxStyle panel = Pinned(0.5f, 0.3f);
		panel.Pad = UI::Padding::XY(26.0f, 14.0f);
		panel.Radius = 16.0f;
		panel.CrossAlign = UI::Align::Center;
		panel.Background = Plum(0.85f * alpha);
		ui.BeginBox("reveil", panel);
		ui.Text("You wake up at your camp", 20.0f, Peach().WithAlpha(alpha));
		ui.Text("Half of the bag was lost on the way.", 14.0f, Ink().WithAlpha(alpha));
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
		ui.Text(std::format("Day {}, {}, {}", session.Day().Day, session.Day().Clock(), session.Sky().Name()), 13.0f, Ink().WithAlpha(0.75f));
		if (const Omen omen = session.Tonight(); omen != Omen::None) ui.Text(omen == Omen::Restless ? std::format("{}  {} / {}", Omens::Name(omen), std::min(session.Beaten(), GameSession::kToBeat), GameSession::kToBeat) : std::string(Omens::Name(omen)), 13.0f, Peach());
		if (m_Details)
		{
			const VoxelStats stats = Services()->Renderer->Stats();
			const glm::vec3 at = session.GetPlayer().GetBody().Position;
			ui.Text(std::format("{:.1f}  {:.1f}  {:.1f}", at.x, at.y, at.z), 13.0f, Ink());
			ui.Text(std::format("{} sections, {} draws, {}k triangles, {} MB", stats.Sections, stats.Drawn, stats.Triangles / 1000, stats.Bytes >> 20), 13.0f, Ink());
			ui.Text(std::format("{} creatures", session.Creatures().Count()), 13.0f, Ink());
			ui.Text(std::format("{} jobs waiting", session.Streamer().Waiting()), 13.0f, Ink());
		}
		ui.EndBox();
	}

	std::unordered_map<ItemId, std::uint32_t> m_Pictures;
	const Item* m_LastHeld = nullptr;
	const Recipe* m_Chosen = nullptr;
	int m_Page = 0;   // of what can be made
	float m_NameTime = 0.0f;
	int m_Carried = -1;
	std::vector<StorageNetwork::Entry> m_Kept;   // what the network holds, as listed a moment ago
	std::string m_Search, m_Note;
	bool m_Writing = false;
	int m_WayPage = 0;
	float m_NextList = 0.0f;
	int m_KeptPage = 0;
	bool m_Making = false;
	bool m_Details = false;
};

TNGINE_SCRIPT(HudScript)
