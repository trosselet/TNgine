// Sandbox: a small game built on TNgine.
// - ECS scene (entities + components) rendered by the SceneRenderer
// - Behaviour written in C++ scripts (Sandbox/Scripts), live coded on save
// - Edited and played in the TNgine editor (EditorLayer): hierarchy, inspector, gizmos, undo,
//   Play / Stop, scene saved to Content/Assets/Scenes/Sandbox.tscene (Ctrl+S / Ctrl+L)

#include <Engine/TNgine.h>
#include <Editor/EditorLayer.h>
#include <Platform/OS/PlatformUtils.h>

#include <glm/gtc/constants.hpp>

using namespace TNgine;

namespace
{
	// Values written by tngine_add_script_module() (Sandbox/CMakeLists.txt).
	ScriptModuleDesc GetScriptModuleDesc()
	{
		ScriptModuleDesc desc;
		desc.Name = TNGINE_SCRIPT_MODULE_NAME;
		desc.Directory = Platform::GetExecutableDirectory().String();
#if defined(TNGINE_ENABLE_HOT_RELOAD)
		// Live coding: edits in Sandbox/Scripts rebuild the module through CMake.
		desc.SourceDirectory = TNGINE_SCRIPT_SOURCE_DIR;
		desc.BuildCommand = std::string("\"") + TNGINE_CMAKE_COMMAND + "\" --build \"" + TNGINE_BUILD_DIR + "\" --target " +
			TNGINE_SCRIPT_MODULE_NAME + " --config " + TNGINE_BUILD_CONFIG;
		desc.BuildEnvironmentFile = TNGINE_SCRIPT_BUILD_ENV;   // empty except MSVC + Ninja
#endif
		return desc;
	}

	// The default scene (first run, or Reset): plain ECS data; behaviour lives in Sandbox/Scripts.
	void BuildScene(EditorLayer& editor)
	{
		Scene& scene = editor.GetScene();

		Entity sun = scene.CreateEntity("Sun");
		sun.GetTransform().Rotation = { glm::radians(-55.0f), glm::radians(35.0f), 0.0f };
		sun.AddComponent<DirectionalLightComponent>();

		Entity camera = scene.CreateEntity("Camera");
		camera.AddComponent<CameraComponent>();
		camera.AddComponent<ScriptComponent>("OrbitCamera");

		Entity ground = editor.CreateMeshEntity("Ground", "plane", { 0, 0, 0 }, { 0.36f, 0.42f, 0.36f, 1.0f });
		ground.GetTransform().Scale = { 24.0f, 1.0f, 24.0f };

		Entity spinner = editor.CreateMeshEntity("Spinner", "cube", { 0, 1.2f, 0 }, { 0.95f, 0.55f, 0.25f, 1.0f });
		spinner.GetTransform().Scale = glm::vec3(1.4f);
		spinner.AddComponent<ScriptComponent>("Rotator");

		// Child: inherits the spinner's rotation, so it orbits around it.
		Entity moon = editor.CreateMeshEntity("Moon", "sphere", { 1.1f, 0.0f, 0.0f }, { 0.55f, 0.75f, 1.0f, 1.0f }, spinner);
		moon.GetTransform().Scale = glm::vec3(0.35f);
		auto& moonMaterial = moon.GetComponent<MeshRendererComponent>();
		moonMaterial.Emissive = { 0.45f, 0.65f, 1.0f };   // glows without any light
		moonMaterial.EmissiveStrength = 2.5f;   // above the bloom threshold: it glows

		Entity bouncer = editor.CreateMeshEntity("Bouncer", "sphere", { -3.0f, 1.0f, -1.0f }, { 0.85f, 0.3f, 0.45f, 1.0f });
		bouncer.AddComponent<ScriptComponent>("Bob");

		Entity player = editor.CreateMeshEntity("Player", "cube", { 3.0f, 0.5f, 1.5f }, { 0.35f, 0.85f, 0.45f, 1.0f });
		player.AddComponent<ScriptComponent>("Player");

		// The camera orbits around the player (the OrbitCamera script's Follow field).
		ScriptValue follow;
		follow.Type = ScriptValue::Kind::Entity;
		follow.Id = player.GetUUID();
		camera.GetComponent<ScriptComponent>().Values["Follow"] = follow;

		// Imported glTF model: a hierarchy of plain entities (Content/Assets/Models/Table).
		if (Entity table = editor.ImportModel("Models://Table/table.gltf", { -2.5f, 0.0f, 2.5f }))
		{
			table.GetTransform().Rotation.y = glm::radians(20.0f);
		}

		// PBR material samples: polished to rough gold, then polished to rough plastic.
		Entity materials = scene.CreateEntity("Materials");
		materials.GetTransform().Position = { 0.0f, 0.45f, -4.0f };
		for (int row = 0; row < 2; ++row)
		{
			for (int i = 0; i < 5; ++i)
			{
				const bool metal = row == 0;
				const std::string name = std::string(metal ? "Gold " : "Plastic ") + std::to_string(i + 1);
				const glm::vec4 color = metal ? glm::vec4(1.0f, 0.78f, 0.34f, 1.0f) : glm::vec4(0.8f, 0.12f, 0.1f, 1.0f);
				Entity ball = editor.CreateMeshEntity(name, "sphere", { float(i - 2) * 1.1f, 0.0f, float(row) * 1.1f }, color, materials);
				ball.GetTransform().Scale = glm::vec3(0.45f);
				auto& material = ball.GetComponent<MeshRendererComponent>();
				material.Metallic = metal ? 1.0f : 0.0f;
				material.Roughness = 0.08f + 0.22f * float(i);
			}
		}

		// Local lights: a cyan lamp over the sample spheres, a spot on the player's start.
		Entity lamp = scene.CreateEntity("Lamp", materials);
		lamp.GetTransform().Position = { 0.0f, 1.3f, 0.55f };
		auto& lampLight = lamp.AddComponent<PointLightComponent>();
		lampLight.Color = { 0.3f, 0.85f, 1.0f };
		lampLight.Intensity = 6.0f;
		lampLight.Range = 5.0f;

		Entity spot = scene.CreateEntity("Spotlight");
		spot.GetTransform().Position = { 3.0f, 4.0f, 3.5f };
		spot.GetTransform().Rotation = { glm::radians(-65.0f), 0.0f, 0.0f };
		auto& spotLight = spot.AddComponent<SpotLightComponent>();
		spotLight.Color = { 1.0f, 0.45f, 0.8f };
		spotLight.Intensity = 30.0f;

		Entity spawner = scene.CreateEntity("Spawner");
		spawner.AddComponent<ScriptComponent>("Spawner");

		editor.Select(player);
	}

	// A small engine UI demo in the settings window (F2): text fields with focus and Enter.
	struct ChatDemo
	{
		std::string PlayerName = "Player";
		std::string Input;
		std::vector<std::string> Log;

		void Draw(UI::Context& ui)
		{
			ui.InputText("Player name", PlayerName, { .Placeholder = "Enter your name", .MaxLength = 24 });
			ui.InputText("Chat", Input, { .Placeholder = "Type and press Enter" });
			if (ui.IsLastItemSubmitted() && !Input.empty())
			{
				Log.push_back((PlayerName.empty() ? std::string("Player") : PlayerName) + ": " + Input);
				if (Log.size() > 4) Log.erase(Log.begin());
				Input.clear();
				ui.SetKeyboardFocus("Chat");
			}
			for (const std::string& line : Log)
			{
				ui.LabelDim(line);
			}
		}
	};
}

class SandboxApp final : public Application
{
public:
	explicit SandboxApp(const ApplicationSpecification& spec) : Application(spec)
	{
		EditorSettings settings;
		settings.ScenePath = "Scenes://Sandbox.tscene";
		settings.SceneName = "Sandbox";
		settings.SelectOnLoad = "Player";
		settings.Scripts = GetScriptModuleDesc();
		settings.PlayOnStart = false;  // opens in edit mode, like Unity / Unreal: press Play (Ctrl+P) to run it
		settings.PlayHint = "WASD move  -  Space jump  -  E crate  -  RMB orbit";
		settings.BuildDefaultScene = BuildScene;
		settings.DrawSettings = [this](EditorLayer&, UI::Context& ui) { m_Chat.Draw(ui); };
		PushLayer<EditorLayer>(std::move(settings));

		CLOG_INFO("[Sandbox] WASD move | Space jump | E drop crate | RMB orbit | F2 settings | Esc quit");
	}

private:
	ChatDemo m_Chat;
};

TNgine::Application* TNgine::CreateApplication(int argc, char** argv)
{
	ApplicationSpecification spec;
	spec.Name = "TNgine Sandbox";
	spec.Window.Width = 1280;
	spec.Window.Height = 720;
	spec.CommandLineArgs.assign(argv + 1, argv + argc);

	return new SandboxApp(spec);
}

#include <Engine/EntryPoint.h>
