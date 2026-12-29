#pragma once

#include <functional>
#include <utility>

#include <Game/Items/Brew.h>
#include <Game/Items/Armour.h>
#include <Game/Items/Backpack.h>
#include <Game/Items/Trinket.h>
#include <Game/Items/Wing.h>

#include "Body.h"
#include "BlockRay.h"
#include "Vitals.h"

namespace Strates
{
	// What the player asks for this frame, whatever the device it comes from.
	struct PlayerIntent
	{
		glm::vec2 Walk{ 0.0f };     // x: right, y: forward, -1..1
		glm::vec2 Turn{ 0.0f };     // radians: yaw, pitch
		bool Jump = false, Dive = false, Run = false;
		bool Break = false, Use = false;
		bool ToggleFlight = false;
		bool Pick = false;          // takes in hand what it looks at
		bool Suit = false;          // takes in hand what suits what it looks at best
	};

	class Player
	{
	public:
		static constexpr float kEyeHeight = 1.6f, kReach = 5.0f, kCrouch = 0.32f;   // kCrouch: how much lower the eyes are then

		void Update(World& world, const PlayerIntent& intent, float dt);

		glm::vec3 Eye() const { return m_Body.Position + glm::vec3(0.0f, kEyeHeight + m_Saddle - m_EyeLag - kCrouch * m_Low - (Seated ? 0.55f : 0.0f), 0.0f); }
		glm::vec3 Forward() const;
		float Yaw = 0.0f, Pitch = 0.0f;
		float Crouching() const { return m_Low; }   // 0..1: on its way down, or up

		Body& GetBody() { return m_Body; }
		const Body& GetBody() const { return m_Body; }
		Vitals& Health() { return m_Vitals; }
		const Vitals& Health() const { return m_Vitals; }
		Inventory& Bag() { return m_Bag; }
		const Inventory& Bag() const { return m_Bag; }
		const BlockHit& Target() const { return m_Target; }
		float BreakProgress() const { return m_BreakProgress; }   // 0..1
		// The shield it holds up now, if any, and where it is in the bag (-1: none at hand).
		const Item* Raised() const { return m_Guard > 0.0f && ShieldSlot() >= 0 ? m_Bag.At(ShieldSlot()).What : nullptr; }
		int ShieldSlot() const;
		float Drawn() const { return m_Drawn; }                   // the bow it draws, 0..1
		// On something that carries it `saddle` higher (0: on foot again). False, and nothing changes, when
		// there is no room.
		bool Ride(const World& world, float saddle, bool sure = false);   // sure: on something no fall hurts
		bool Riding() const { return m_Saddle > 0.0f; }
		bool Soaring() const { return m_Soaring; }                // on its wing
		const UseContext::Bite& Hook() const { return m_Hook; }   // what it hangs from, when On
		void LetGo() { m_Hook.On = false; }
		// Pushed by a blow that comes from there: it loses its footing for a moment, and its head goes with it.
		void Shove(const glm::vec3& from, float harm);
		// Moves the view a little: x leans it to the side, y tips it. It comes back by itself.
		void Shake(const glm::vec2& lean) { m_Lean = glm::clamp(m_Lean + lean, -0.16f, 0.16f); }
		const glm::vec2& Lean() const { return m_Lean; }
		// Where the last blow came from, seen from above: x to the right, y ahead.
		glm::vec2 BlowSide() const { return m_BlowSide; }
		void Open(Station station, const glm::ivec3& at) { m_Opened = station; m_OpenedAt = at; }
		bool Flying = false;
		bool Seated = false;                  // in something that moves it (Vehicles/Fleet)
		bool Carried = false;                 // hung from something that moves it (Vehicles/Ziplines)
		bool Glides = false;                  // holding the jump, it falls slowly (a mantle)
		float DigSpeed = 1.0f, Pace = 1.0f;   // what it has learnt (Callings)
		ItemStack Worn;                       // a mantle
		ItemStack Sail;                       // a wing, on its back
		const Strates::Wing* Sails() const { return dynamic_cast<const Strates::Wing*>(Sail.What); }
		ItemStack Pack;                       // a backpack, there too
		const Backpack* Packs() const { return dynamic_cast<const Backpack*>(Pack.What); }
		Trinket::Set Trinkets;                // and what hangs with it
		Armour::Suit Suit;                    // its armour
		Draughts Drunk;                       // and what it drank
		Boons Helped;                         // what those are worth
		// Something it just learnt about what it used, once.
		std::string TakeTold() { return std::exchange(m_Told, {}); }
		// The creature just called with a bell, once.
		std::string TakeCalled() { return std::exchange(m_Called, {}); }
		// What using something just gave it, once: the key of an item.
		std::string TakeGiven() { return std::exchange(m_Given, {}); }
		// What it just threw, once; Harm 0 when nothing.
		Shot TakeThrown() { return std::exchange(m_Thrown, {}); }
		// The vehicle it just put somewhere, once; its key is empty when there is none.
		std::pair<std::string, glm::vec3> TakeLaunched() { return { std::exchange(m_Launched, {}), m_LaunchedAt }; }
		bool TakeSleep() { return std::exchange(m_Sleeps, false); }
		bool TakeWhistle() { return std::exchange(m_Whistles, false); }
		UseContext::Ring TakeWave() { return std::exchange(m_Wave, {}); }
		bool TakeLine() { return std::exchange(m_Line, false); }   // its line was thrown or pulled, once
		// The noise it makes, and where.
		std::function<void(Sound, const glm::vec3&)> Heard;
		// The station whose use was just asked for, once; Hand when there is none.
		Station TakeOpened() { return std::exchange(m_Opened, Station::Hand); }
		Station LastOpened() const { return m_Opened; }   // not taken yet
		const glm::ivec3& OpenedAt() const { return m_OpenedAt; }
		// Blocks that are not to be broken now (a shelf with things on it).
		std::function<bool(const glm::ivec3& at)> Keeps;

	private:
		void Walk(const World& world, const PlayerIntent& intent, float dt);
		void Soar(const World& world, const PlayerIntent& intent, const glm::vec3& ahead, bool pushing, float dt);   // what trinkets do in the air
		void Hang(const PlayerIntent& intent, float dt);          // pulled by its grapple
		void Fly(const World& world, const Strates::Wing& wing, float dt);
		// The block whose air rises where it is, if any, and how far below: null when there is none.
		const BlockTraits* Draft(const World& world, float& below) const;
		void Work(World& world, const PlayerIntent& intent, float dt);
		void UseHeld(World& world, float drawn, bool pressed);
		// Holds its shield up, or puts it down. True: both hands are taken.
		bool Raise(const World& world, const PlayerIntent& intent, bool pressed, float dt);
		static constexpr float kParry = 0.22f, kParryRest = 0.7f;   // seconds
		float m_Guard = 0.0f, m_GuardRest = 0.0f;                  // since it is up; before it can parry again
		bool m_GuardLate = false, m_HandsBusy = false;
		float m_Low = 0.0f;
		bool m_Stoops = false;

		Body m_Body;
		Inventory m_Bag;
		Vitals m_Vitals;
		BlockHit m_Target;
		glm::ivec3 m_Breaking{ 0, -1, 0 };
		std::vector<glm::ivec3> m_Around;   // what a wide tool still has to break: one a frame
		void BreakAround(World& world);
		float m_BreakProgress = 0.0f;
		float m_UseWait = 0.0f, m_BreakWait = 0.0f;
		bool m_Using = false;
		float m_Drawn = 0.0f;               // over 0: drawing what is held in m_DrawnSlot
		int m_DrawnSlot = 0;
		std::string m_Called, m_Given, m_Told, m_Launched;
		glm::vec3 m_LaunchedAt{ 0.0f };
		Shot m_Thrown;
		bool m_Sleeps = false;
		bool m_Whistles = false;
		UseContext::Ring m_Wave;
		bool m_Line = false;
		UseContext::Bite m_Hook;
		int m_HookSlot = 0;
		bool m_Soaring = false;
		float m_WingPace = 0.0f;
		float m_Stagger = 0.0f;             // seconds before its feet hold again
		glm::vec2 m_Lean{ 0.0f }, m_BlowSide{ 0.0f };
		float m_Stride = 0.0f;
		bool m_Sure = false;
		float m_Saddle = 0.0f, m_EyeLag = 0.0f;
		int m_Blocked = 0;
		bool m_Drawing = false;             // the sling, until it is ready again
		bool m_Wet = false;
		int m_Leapt = 0;                    // jumps in the air since the ground
		bool m_JumpHeld = false, m_DiveHeld = false;
		float m_SlipWait = 0.0f;
		Station m_Opened = Station::Hand;
		glm::ivec3 m_OpenedAt{ 0 };
	};
}
