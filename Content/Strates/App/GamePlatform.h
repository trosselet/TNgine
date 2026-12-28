#pragma once

#include <Engine/Application.h>

#include <Game/Session/GameServices.h>

namespace Strates
{
	// The window and the mouse of the engine, as the game asks for them.
	class GamePlatform final : public IGamePlatform
	{
	public:
		GamePlatform(TNgine::Application& app, std::string worlds) : m_App(app), m_Worlds(std::move(worlds)) {}

		void CaptureCursor(bool captured) override;
		bool IsCursorCaptured() const override { return m_Captured; }
		glm::vec2 MouseMove() const override;
		bool ButtonHeld(int button) const override;
		bool ButtonPressed(int button) const override;
		float Wheel() const override;
		glm::vec2 ViewSize() const override;
		std::string SaveFolder() const override;
		std::string SettingsFile() const override;
		void Apply(const Settings& settings) override;
		void Quit() override { m_App.Close(); }

		// Every frame, before the game: keeps the cursor held (the interface may have shown it again).
		void Update();

	private:
		TNgine::Application& m_App;
		std::string m_Worlds;   // the folder of the worlds, beside the executable
		Settings m_Applied;
		bool m_Captured = false;
		int m_IgnoreMoves = 0;   // the jump of the cursor when it is caught
	};
}
