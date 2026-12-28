#include "Herds.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	Creature* Herds::BodyOf(Population& creatures, const Head& head)
	{
		Creature* found = nullptr;
		if (head.Tag) creatures.EachOne([&](Creature& who, const CreatureKind&) { if (who.Kept == head.Tag) found = &who; });
		return found;
	}

	bool Herds::Eats(Inventory& trough, const ItemRegistry& items, const char* what)
	{
		const Item* food = items.Find(what);
		return food && trough.CountOf(*food) > 0 && trough.Take(*food, 1) == 0;
	}

	void Herds::Give(const World& world, const ItemRegistry& items, const ivec3& at, const char* what) const
	{
		const Item* item = items.Find(what);
		if (!item) return;
		// In a chest close to the trough; without one, or when it is full, in the trough.
		for (int y = -1; y <= 2; ++y) for (int z = -5; z <= 5; ++z) for (int x = -5; x <= 5; ++x)
			if (const ivec3 there = at + ivec3(x, y, z); world.BlockAt(there).GetStation() == Station::Shelf)
				if (Inventory* chest = ChestAt ? ChestAt(there) : nullptr; chest && chest->Add(*item, 1) == 0) return;
		if (Inventory* trough = TroughAt(at)) trough->Add(*item, 1);
	}

	Creature* Herds::Bring(const World& world, Population& creatures, const ivec3& at, Head& head)
	{
		const CreatureKind* kind = creatures.Find(head.Kind);
		if (!kind) return nullptr;
		Body room;
		room.Width = kind->Width;
		room.Height = kind->Height;
		const auto fits = [&](const vec3& there) { return world.IsLoaded(BlockAt(there)) && !room.Overlaps(world, there) && world.TraitsAt(BlockAt(there)).Fluid == kind->Swims; };
		vec3 there = head.At;
		for (int i = 0; i < 40 && !fits(there); ++i)
		{
			const float angle = float(i) * 2.4f, far = 1.4f + 0.08f * float(i);
			there = vec3(at) + vec3(0.5f + std::sin(angle) * far, 0.05f + float(i % 3), 0.5f + std::cos(angle) * far);
		}
		if (!fits(there)) return nullptr;   // walled in: later, perhaps
		Creature& who = creatures.Add(*kind, there);
		head.Tag = who.Kept = m_NextTag++;
		head.At = there;
		who.Growth = head.Growth;
		who.Tie.Does = Bond::Order::Guard;   // it goes about the trough
		who.Tie.Post = vec3(at) + vec3(0.5f, 0.0f, 0.5f);
		return &who;
	}

	void Herds::Tend(const World& world, Population& creatures, const ItemRegistry& items, const ivec3& at, Pen& pen, float dt)
	{
		Inventory* trough = TroughAt(at);
		if (!trough) return;
		// Who comes to eat there, and stays.
		creatures.EachOne([&](Creature& who, const CreatureKind& kind)
		{
			if (int(pen.Heads.size()) >= kMost || who.Kept || who.IsFriend() || !who.Alive() || !*who.Craves() || glm::length(who.GetBody().Position - vec3(at)) > kDraws) return;
			if (!Eats(*trough, items, who.Craves())) return;
			who.Kept = m_NextTag++;
			who.Tie.Does = Bond::Order::Guard;
			who.Tie.Post = vec3(at) + vec3(0.5f, 0.0f, 0.5f);
			pen.Heads.push_back({ kind.Key, 1.0f, kMeal, 0.0f, 0.0f, who.GetBody().Position, who.Kept });
		});

		std::erase_if(pen.Heads, [&](Head& head)
		{
			Creature* who = head.Tag ? BodyOf(creatures, head) : Bring(world, creatures, at, head);
			if (!who) return head.Tag != 0;   // it fell
			if (!who->Alive()) return true;
			if (who->IsFriend()) { who->Kept = 0; who->Growth = 1.0f; who->Tie = {}; return true; }   // it goes with the player now
			head.At = who->GetBody().Position;
			if (head.Fed <= 0.0f && Eats(*trough, items, who->Craves())) head.Fed = kMeal;
			if (head.Fed <= 0.0f) return false;   // hungry: it only waits
			head.Fed -= dt;
			if (head.Growth < 1.0f) { who->Growth = head.Growth = std::min(1.0f, head.Growth + dt / kGrown); return false; }
			if ((head.Gift += dt) >= kGift) { head.Gift = 0.0f; if (*who->Sheds()) Give(world, items, at, who->Sheds()); }
			head.Young = std::min(head.Young + dt, kYoung);
			return false;
		});
		// Two of a kind that ate well.
		const std::size_t all = pen.Heads.size();
		for (std::size_t a = 0; a < all; ++a) for (std::size_t b = a + 1; b < all; ++b)
		{
			if (int(pen.Heads.size()) >= kMost || pen.Heads[a].Kind != pen.Heads[b].Kind || std::min(pen.Heads[a].Young, pen.Heads[b].Young) < kYoung || std::min(pen.Heads[a].Fed, pen.Heads[b].Fed) <= 0.0f) continue;
			pen.Heads[a].Young = pen.Heads[b].Young = 0.0f;
			const Head young{ pen.Heads[a].Kind, 0.0f, kMeal, 0.0f, 0.0f, pen.Heads[a].At, 0 };
			pen.Heads.push_back(young);
			if (OnBorn) OnBorn(young.Kind);
		}
	}

	void Herds::Update(const World& world, Population& creatures, const ItemRegistry& items, const vec3& player, float dt)
	{
		if ((m_Wait += dt) < 1.0f) return;
		const float passed = std::exchange(m_Wait, 0.0f);
		std::erase_if(m_Pens, [&](auto& entry)
		{
			const ivec3 at(entry.first[0], entry.first[1], entry.first[2]);
			Pen& pen = entry.second;
			const bool about = glm::length(vec3(at) - player) < kNear && world.IsLoaded(at);
			if (about && world.BlockAt(at).GetStation() != Station::Trough)   // taken away: they are free
			{
				for (const Head& head : pen.Heads) if (Creature* who = BodyOf(creatures, head)) { who->Kept = 0; who->Tie = {}; }
				return true;
			}
			if (about) Tend(world, creatures, items, at, pen, passed);
			else for (Head& head : pen.Heads)
				if (Creature* who = BodyOf(creatures, head)) { head.At = who->GetBody().Position; head.Tag = 0; creatures.PutAway(*who); }
			return false;
		});
	}

	void Herds::Rest(Population& creatures)
	{
		for (auto& [at, pen] : m_Pens) for (Head& head : pen.Heads)
		{
			if (const Creature* who = BodyOf(creatures, head)) head.At = who->GetBody().Position;
			head.Tag = 0;
		}
	}

	int Herds::Heads(const ivec3& at) const
	{
		const auto found = m_Pens.find({ at.x, at.y, at.z });
		return found == m_Pens.end() ? 0 : int(found->second.Heads.size());
	}

	int Herds::Young(const ivec3& at) const
	{
		const auto found = m_Pens.find({ at.x, at.y, at.z });
		return found == m_Pens.end() ? 0 : int(std::count_if(found->second.Heads.begin(), found->second.Heads.end(), [](const Head& head) { return head.Growth < 1.0f; }));
	}

	// "x y z kind growth fed gift young x y z kind ...|x y z ...|"
	std::string Herds::Save(Population& creatures)
	{
		std::ostringstream out;
		for (const auto& [at, pen] : m_Pens)
		{
			out << at[0] << ' ' << at[1] << ' ' << at[2];
			for (const Head& head : pen.Heads)
			{
				const Creature* who = BodyOf(creatures, head);
				const vec3 there = who ? who->GetBody().Position : head.At;
				out << ' ' << head.Kind << ' ' << head.Growth << ' ' << head.Fed << ' ' << head.Gift << ' ' << head.Young << ' ' << there.x << ' ' << there.y << ' ' << there.z;
			}
			out << '|';
		}
		return out.str();
	}

	void Herds::Load(const std::string& text)
	{
		m_Pens.clear();
		std::istringstream pens(text);
		for (std::string one; std::getline(pens, one, '|');)
		{
			std::istringstream in(one);
			std::array<int, 3> at;
			if (!(in >> at[0] >> at[1] >> at[2])) continue;
			Pen& pen = m_Pens[at];
			for (Head head; int(pen.Heads.size()) < kMost && in >> head.Kind >> head.Growth >> head.Fed >> head.Gift >> head.Young >> head.At.x >> head.At.y >> head.At.z;) pen.Heads.push_back(head);
		}
	}
}
