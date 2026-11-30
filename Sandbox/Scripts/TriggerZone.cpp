#include <ScriptAPI/Script.h>

using namespace TNgine;

// On an entity with a collider marked Is trigger: paints what enters, counts what is inside.
class TriggerZone : public Script
{
public:
	glm::vec3 TintColor = { 1.0f, 0.75f, 0.2f };
	std::string EnterSound = "Audio://chime.wav";
	int Inside = 0;   // shown live in the inspector while playing

	void OnTriggerEnter(Entity other) override
	{
		++Inside;
		if (auto* renderer = other.TryGetComponent<MeshRendererComponent>()) renderer->Color = glm::vec4(TintColor, 1.0f);
		if (!EnterSound.empty()) PlaySoundAt(EnterSound, GetScene().GetWorldPosition(other), 0.7f);
		Log("{} entered {} ({} inside)", other.GetName(), Self().GetName(), Inside);
	}

	void OnGUI(UI::Context& ui) override
	{
		UI::BoxStyle panel;
		panel.Pad = UI::Padding::XY(14.0f, 8.0f);
		panel.Radius = 8.0f;
		panel.Background = UI::Color::Hex(0x0B0D12, 0.6f);
		ui.BeginBox("##zone_hud", panel);
		ui.Text(std::format("{}: {} inside", Self().GetName(), Inside), 16.0f, Inside > 0 ? UI::Color(TintColor.r, TintColor.g, TintColor.b, 1.0f) : UI::Color::Hex(0x9AA3B5));
		ui.EndBox();
	}

	void OnTriggerExit(Entity other) override
	{
		--Inside;
		Log("{} left {} ({} inside)", other.GetName(), Self().GetName(), Inside);
	}
};

TNGINE_SCRIPT(TriggerZone)
