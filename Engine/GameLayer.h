#ifndef GAME_LAYER_H__INCLUDED
#define GAME_LAYER_H__INCLUDED

#include <memory>
#include <string>

#include <Render/Assets/AssetManager.h>
#include <Scene/Prefab.h>
#include <Scene/Scene.h>
#include <Scene/SceneRenderer.h>
#include <Scripting/ScriptEngine.h>

#include "Layer.h"
#include "SceneRuntime.h"

namespace TNgine
{
	struct GameSettings
	{
		std::string StartScene = "Scenes://Main.tscene";
		ScriptModuleDesc Scripts;   // empty name: no scripts
		bool ShowFps = false;
	};

	// A scene played as a game, without the editor (the standalone player, TNginePlayer): the
	// scene's primary camera fills the window, scripts get all the input, OnGUI is the interface.
	class GameLayer : public Layer
	{
	public:
		explicit GameLayer(GameSettings settings) : Layer("Game"), m_Settings(std::move(settings)) {}

		void OnAttach() override;
		void OnDetach() override;
		void OnUpdate(Timestep dt) override;
		void OnRender(RHICommandList& cmd) override;
		void OnUI(UI::Context& ui) override;

		Scene& GetScene() { return m_Scene; }
		// Replaces the running scene now ("Level2", "Scenes://Menu.tscene", empty: the current one).
		bool LoadScene(const std::string& path);

	private:
		SceneSerializerContext GetSerializerContext() const;

		GameSettings m_Settings;
		std::unique_ptr<AssetManager> m_Assets;
		PrefabLibrary m_Prefabs;
		std::unique_ptr<SceneRenderer> m_Renderer;
		ScriptEngine m_Scripts;   // before the scene it runs (destroyed after it)
		Scene m_Scene;
		SceneRuntime m_Runtime;
		std::string m_ScenePath;
		bool m_SceneRequested = false;
		std::string m_SceneRequest;
		bool m_Paused = false;                   // by a script (a pause menu)
	};
}

#endif // !GAME_LAYER_H__INCLUDED
