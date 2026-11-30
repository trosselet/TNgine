// Editor: scene files (open / new / save as) and the Assets window (scenes, models, textures).

#include "EditorLayer.h"

#include <Engine/TNgine.h>
#include <Render/Assets/AssetFile.h>

using namespace TNgine;

namespace
{
	std::string FileName(const std::string& path)
	{
		const size_t slash = path.find_last_of("/\\");
		return slash == std::string::npos ? path : path.substr(slash + 1);
	}

	std::string FileStem(const std::string& path)
	{
		std::string name = FileName(path);
		const size_t dot = name.rfind('.');
		return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
	}

	// "Level 2" -> "Scenes://Level 2.tscene"; full paths are kept.
	std::string ScenePathFromInput(std::string input)
	{
		if (input.find("://") == std::string::npos && input.find_first_of("/\\") == std::string::npos) input = "Scenes://" + input;
		if (AssetExtension(input) != ".tscene") input += ".tscene";
		return input;
	}
}

// ------------------------------------------------------------------------------------------------
// Scene files
// ------------------------------------------------------------------------------------------------

bool EditorLayer::OpenScene(const std::string& path)
{
	const std::string previous = m_Settings.ScenePath;
	m_Settings.ScenePath = path;
	if (!LoadScene())
	{
		const std::string status = m_SceneStatus;
		m_Settings.ScenePath = previous;
		m_SceneStatus = status;
		return false;
	}
	m_ScenePathInput = FileStem(path);
	return true;
}

void EditorLayer::NewScene(const std::string& path)
{
	m_Settings.ScenePath = path;
	DiscardPlay();
	m_Scene.Clear();
	m_Scene.SetName(FileStem(path));
	m_Selected = {};
	BuildStarterScene();
	ResetHistory();
	m_SavedState = {};   // never saved: marked as changed until it is
	m_Dirty = true;
	m_ScenePathInput = FileStem(path);
	m_SceneStatus = "New scene (not saved yet)";
}

bool EditorLayer::SaveSceneAs(const std::string& path)
{
	const std::string previous = m_Settings.ScenePath;
	m_Settings.ScenePath = path;
	m_Scene.SetName(FileStem(path));
	if (!SaveScene())
	{
		m_Settings.ScenePath = previous;
		return false;
	}
	return true;
}

void EditorLayer::BuildStarterScene()
{
	Entity sun = m_Scene.CreateEntity("Sun");
	sun.GetTransform().Rotation = { glm::radians(-55.0f), glm::radians(35.0f), 0.0f };
	sun.AddComponent<DirectionalLightComponent>();

	Entity camera = m_Scene.CreateEntity("Camera");
	camera.GetTransform().Position = { 0.0f, 3.0f, 8.0f };
	camera.GetTransform().Rotation = { glm::radians(-18.0f), 0.0f, 0.0f };
	camera.AddComponent<CameraComponent>();

	Entity ground = CreateMeshEntity("Ground", "plane", { 0.0f, 0.0f, 0.0f }, { 0.4f, 0.45f, 0.4f, 1.0f });
	ground.GetTransform().Scale = { 20.0f, 1.0f, 20.0f };
}

// Runs `action` now, or asks for a second click when the scene has unsaved changes.
bool EditorLayer::ConfirmDiscard(const std::string& action)
{
	if (!m_Dirty || m_PendingDiscard == action)
	{
		m_PendingDiscard.clear();
		return true;
	}
	m_PendingDiscard = action;
	m_SceneStatus = "Unsaved changes: click again to discard them";
	return false;
}

// ------------------------------------------------------------------------------------------------
// Assets window
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawAssetsWindow(UI::Context& ui)
{
	if (!m_ShowAssets)
	{
		return;
	}

	UI::WindowOptions options;
	options.Position = { 630.0f, 50.0f };   // right of the inspector
	options.Width = 290.0f;
	options.MaxHeight = 420.0f;
	if (!ui.BeginWindow("Assets", &m_ShowAssets, options))
	{
		return;
	}

	// Listing walks the disk: refresh on demand and when the tab changes, not every frame.
	static const char* kTabs[] = { "Scenes", "Prefabs", "Models", "Textures" };
	ui.BeginRow();
	for (int i = 0; i < 4; ++i)
	{
		if (ui.Button(kTabs[i], { .Width = UI::Size::Grow(), .Primary = m_AssetTab == i, .Height = 24.0f }) && m_AssetTab != i)
		{
			m_AssetTab = i;
			m_AssetList.clear();
			m_AssetListValid = false;
		}
	}
	ui.EndRow();

	if (!m_AssetListValid)
	{
		switch (m_AssetTab)
		{
		case 0: m_AssetList = ListAssetFiles("Scenes://", [](std::string_view p) { return AssetExtension(p) == ".tscene"; }); break;
		case 1: m_AssetList = ListAssetFiles("Prefabs://", [](std::string_view p) { return AssetExtension(p) == ".tprefab"; }); break;
		case 2: m_AssetList = ListAssetFiles("Models://", [](std::string_view p) { return AssetManager::IsModelFile(p); }); break;
		default: m_AssetList = ListAssetFiles("Textures://", [](std::string_view p) { return AssetManager::IsImageFile(p); }); break;
		}
		m_AssetListValid = true;
	}

	if (m_AssetTab == 0)
	{
		// New scene / save as: a name ("Level 2") or a full path.
		ui.BeginRow();
		ui.InputText("###scenename", m_ScenePathInput, { .Placeholder = "Scene name" });
		if (ui.Button("New", { .Height = 26.0f }) && !m_ScenePathInput.empty() && ConfirmDiscard("new"))
		{
			NewScene(ScenePathFromInput(m_ScenePathInput));
		}
		if (ui.Button("Save as", { .Height = 26.0f }) && !m_ScenePathInput.empty())
		{
			if (SaveSceneAs(ScenePathFromInput(m_ScenePathInput))) m_AssetListValid = false;
		}
		ui.EndRow();
	}
	else if (m_AssetTab == 1)
	{
		// The selection (with its children) becomes a prefab named after it.
		if (m_Selected)
		{
			const std::string path = "Prefabs://" + m_Selected.GetName() + ".tprefab";
			if (ui.Button("Save \"" + m_Selected.GetName() + "\" as prefab###saveprefab", { .Width = UI::Size::Grow(), .Height = 26.0f }))
			{
				SavePrefab(m_Selected, path);
			}
		}
		ui.LabelDim("Click to place at the camera target");
	}
	else if (m_AssetTab == 2)
	{
		ui.LabelDim("Click to place at the camera target");
	}
	else
	{
		ui.LabelDim(m_Selected && m_Selected.HasComponent<MeshRendererComponent>()
			? "Click to use on the selection (current slot)" : "Select a mesh to apply a texture");
	}

	if (m_AssetList.empty())
	{
		ui.LabelDim("Nothing here yet");
	}
	for (const std::string& path : m_AssetList)
	{
		const size_t root = path.find("://");
		const std::string label = (root == std::string::npos ? path : path.substr(root + 3)) + "###asset_" + path;
		const bool current = m_AssetTab == 0 && path == m_Settings.ScenePath;
		if (!ui.Button(label, { .Width = UI::Size::Grow(), .Primary = current, .Height = 24.0f, .AlignLeft = true }))
		{
			continue;
		}

		if (m_AssetTab == 0)
		{
			if (!current && ConfirmDiscard("open " + path)) OpenScene(path);
		}
		else if (m_AssetTab == 1)
		{
			InstantiatePrefab(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target);
		}
		else if (m_AssetTab == 2)
		{
			ImportModel(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target);
		}
		else if (m_Selected && m_Selected.HasComponent<MeshRendererComponent>())
		{
			auto& renderer = m_Selected.GetComponent<MeshRendererComponent>();
			const MaterialTextureSlot& slot = kMaterialTextureSlots[std::min(m_TextureSlot, kMaterialTextureSlots.size() - 1)];
			if (Ref<RHITexture> texture = m_Assets->LoadTexture(slot.SRGB ? path : AssetManager::LinearName(path)))
			{
				renderer.*slot.Member = texture;
				m_SceneStatus = std::string(slot.Label) + ": " + FileName(path);
			}
			else
			{
				m_SceneStatus = "Cannot load " + path + " (see the log)";
			}
		}
	}

	if (ui.Button("Refresh", { .Width = UI::Size::Grow(), .Height = 24.0f })) m_AssetListValid = false;   // files added outside
	ui.EndWindow();
}

// ------------------------------------------------------------------------------------------------
// Play mode: scripts change the level
// ------------------------------------------------------------------------------------------------

bool EditorLayer::LoadGameScene(const std::string& request)
{
	// The running level again, or another one (from its file, or the edited scene as it is now).
	const std::string path = request.empty() ? m_GameScenePath : ScenePathFromInput(request);
	SceneSerializer::Json data;
	if (path == m_Settings.ScenePath)
	{
		data = m_EditSnapshot;   // the scene being edited, unsaved changes included
	}
	else
	{
		std::vector<byte> bytes;
		if (!ReadAssetFile(path, bytes))
		{
			CLOG_ERROR("[Editor] LoadScene: cannot read {}", path);
			m_SceneStatus = "LoadScene: " + path + " not found";
			return false;
		}
		try
		{
			data = SceneSerializer::Json::parse(bytes.begin(), bytes.end());
		}
		catch (const std::exception& e)
		{
			CLOG_ERROR("[Editor] LoadScene: {}: {}", path, e.what());
			return false;
		}
	}

	// Everything of the old level ends: scripts (OnDestroy), sounds, contacts, selection.
	m_Scripts.Stop(m_Scene);
	m_Runtime.End(m_Scene, Application::Get().GetAudio());
	m_Selected = m_SelectionPrimary = {};
	m_SelectionSet.clear();

	std::string error;
	if (!SceneSerializer::Load(m_Scene, data, GetSerializerContext(), &error))
	{
		CLOG_ERROR("[Editor] LoadScene: {}: {}", path, error);
		m_SceneStatus = "LoadScene: " + error;
		return false;
	}
	m_Runtime.Begin(m_Scene, Application::Get().GetAudio());
	m_GameScenePath = path;
	m_SceneStatus = "Playing " + FileName(path) + " (Stop returns to " + FileName(m_Settings.ScenePath) + ")";
	CLOG_INFO("[Editor] scene loaded by a script: {}", path);
	return true;
}
