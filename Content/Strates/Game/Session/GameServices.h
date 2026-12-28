#pragma once

#include <string>

#include <glm/glm.hpp>

#include <Game/Render/IVoxelRenderer.h>
#include <Game/Sound/Sounds.h>

#include "Settings.h"

namespace Strates
{
	// The window and the mouse, as a first person game needs them.
	class IGamePlatform
	{
	public:
		virtual ~IGamePlatform() = default;
		// Captured: the cursor is hidden and held, only its movement counts.
		virtual void CaptureCursor(bool captured) = 0;
		virtual bool IsCursorCaptured() const = 0;
		virtual glm::vec2 MouseMove() const = 0;         // pixels since the last frame
		virtual bool ButtonHeld(int button) const = 0;   // 0 left, 1 right, 2 middle
		virtual bool ButtonPressed(int button) const = 0;
		virtual float Wheel() const = 0;
		virtual glm::vec2 ViewSize() const = 0;          // interface units
		virtual std::string SaveFolder() const = 0;
		virtual std::string SettingsFile() const = 0;
		// What depends on the window and the sound: full screen, volume...
		virtual void Apply(const Settings& settings) = 0;
		virtual void Quit() = 0;
	};

	struct GameOptions
	{
		int ViewDistance = 0;       // columns around the player; 0: as in the settings
		int Threads = 2;
		bool Tour = false;          // the camera flies by itself (measurements)
		bool Elites = false;               // every hostile creature is a rare one
		bool Parade = false;               // one creature of each kind waits in front of the player
		bool Storm = false;         // the weather is always at its strongest
		int Omen = 0;               // every night is of this kind (Session/Omens.h); 0: as they come
		bool Silent = false;        // no sound (tests)
		std::string World;          // empty: the main menu asks
		std::string Worlds = "Mondes";   // their folder
		std::uint32_t Seed = 0;     // 0: chosen when the world is made
	};

	// Put by the executable in the context of the scene's registry, read by the scripts:
	//   auto* services = GetScene().GetRegistry().ctx().find<Strates::GameServices>();
	struct GameServices
	{
		IVoxelRenderer* Renderer = nullptr;
		IGamePlatform* Platform = nullptr;
		ISounds* Sounds = nullptr;
		GameOptions Options;
		Settings Likes;
	};
}
