#pragma once

#include <vector>

#include <Engine/GameLayer.h>
#include <UI/Native/Font.h>

#include "GamePlatform.h"
#include "Photo.h"
#include "SoundPlayer.h"
#include "VoxelRenderer.h"

namespace Strates
{
	// The engine's game layer (a scene, its scripts, their interface), lending what the scripts of
	// Strates need and drawing the world with their view.
	class StratesLayer final : public TNgine::GameLayer
	{
	public:
		StratesLayer(TNgine::GameSettings settings, GameOptions options, float tourSeconds, float photoEvery);

		void OnAttach() override;
		void OnDetach() override;
		void OnUpdate(TNgine::Timestep dt) override;
		void OnRender(TNgine::RHICommandList& cmd) override;

	private:
		// The game's own font (Tools/make_font.py).
		void LoadLetters(TNgine::Application& app);
		void Measure(float dt);
		void UpdatePhoto(float dt);

		GameServices m_Services;
		std::unique_ptr<GamePlatform> m_Platform;
		std::unique_ptr<VoxelRenderer> m_Voxels;
		std::unique_ptr<SoundPlayer> m_Sounds;
		std::unique_ptr<TNgine::UI::Font> m_Letters;
		TNgine::UI::Font* m_EngineLetters = nullptr;

		// F2 (the world alone), or every few seconds with --photo (the interface too).
		std::unique_ptr<Photo> m_Photo;
		bool m_PhotoAsked = false;
		float m_PhotoEvery = 0.0f, m_PhotoTime = 0.0f;
		int m_PhotoCount = 0;

		// --tour: the frame times while the camera flies, written to the log at the end.
		float m_TourSeconds = 0.0f, m_Elapsed = 0.0f;
		std::vector<float> m_FrameTimes;
		double m_GpuTime = 0.0;
	};
}
