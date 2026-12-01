#include <doctest/doctest.h>

#include <Engine/InputActions.h>
#include <Platform/Input/Input.h>

using namespace TNgine;

namespace
{
	void Pad(bool connected, std::initializer_list<GamepadButton> pressed = {}, float leftX = 0.0f, float leftY = 0.0f, GamepadType type = GamepadType::Xbox)
	{
		bool buttons[static_cast<int>(GamepadButton::Count)] = {};
		for (GamepadButton b : pressed) buttons[static_cast<int>(b)] = true;
		float axes[static_cast<int>(GamepadAxis::Count)] = { leftX, leftY, 0.0f, 0.0f, -1.0f, -1.0f };
		Input::SetGamepad(0, connected, buttons, axes, type, connected ? "Test pad" : "");
	}

	void ReleaseAll()
	{
		for (int k = 0; k < Input::MaxKeys; ++k) Input::SetKey(static_cast<Key>(k), false);
		Pad(false);
		Input::Update();
		Input::Update();
	}
}

TEST_SUITE("Input")
{
	TEST_CASE("Gamepads: detected as Xbox / PlayStation / Nintendo, dead zone, button edges")
	{
		CHECK(Input::DetectGamepadType("Wireless Controller", "030000004c050000e60c000000000000") == GamepadType::PlayStation);   // Sony vendor
		CHECK(Input::DetectGamepadType("Controller (XBOX 360 For Windows)", "030000005e0400008e02000000000000") == GamepadType::Xbox);
		CHECK(Input::DetectGamepadType("Pro Controller", "030000007e0500000920000000000000") == GamepadType::Nintendo);
		CHECK(Input::DetectGamepadType("PS4 Controller", "") == GamepadType::PlayStation);   // by name
		CHECK(Input::DetectGamepadType("Xbox Series Controller", nullptr) == GamepadType::Xbox);
		CHECK(Input::DetectGamepadType("Some arcade stick", "0300000012340000abcd000000000000") == GamepadType::Generic);

		ReleaseAll();
		CHECK(Input::FirstGamepad() == -1);
		Pad(true, { GamepadButton::A }, 0.1f, -0.9f, GamepadType::PlayStation);
		CHECK(Input::FirstGamepad() == 0);
		CHECK(Input::GetGamepadType(0) == GamepadType::PlayStation);
		CHECK(std::string(Input::GetGamepadName(0)) == "Test pad");
		CHECK(Input::IsGamepadButtonPressed(GamepadButton::A));
		CHECK(Input::IsGamepadButtonDown(GamepadButton::A));
		CHECK(Input::GetGamepadAxis(GamepadAxis::LeftX) == 0.0f);                          // inside the dead zone
		CHECK(Input::GetGamepadAxis(GamepadAxis::LeftY) == doctest::Approx(-(0.9f - 0.15f) / 0.85f));
		CHECK(Input::GetGamepadAxis(GamepadAxis::LeftTrigger) == doctest::Approx(0.0f));   // -1 from GLFW: released
		Input::Update();
		CHECK_FALSE(Input::IsGamepadButtonDown(GamepadButton::A));   // held, not new
		CHECK(Input::IsGamepadButtonPressed(GamepadButton::A));
		ReleaseAll();
	}

	TEST_CASE("Actions and axes: keyboard and gamepad, edges, clamping, names, saved")
	{
		InputActions actions;
		actions.SetDefaults();
		ReleaseAll();
		CHECK(actions.Axis("Horizontal") == 0.0f);
		CHECK_FALSE(actions.Pressed("Jump"));

		Input::SetKey(Key::D, true);
		CHECK(actions.Axis("Horizontal") == doctest::Approx(1.0f));
		Input::SetKey(Key::Right, true);
		CHECK(actions.Axis("Horizontal") == doctest::Approx(1.0f));   // clamped
		Input::SetKey(Key::A, true);
		Input::SetKey(Key::Right, false);
		CHECK(actions.Axis("Horizontal") == doctest::Approx(0.0f));   // both ways cancel
		ReleaseAll();

		Input::SetKey(Key::Space, true);
		CHECK(actions.Pressed("Jump"));
		CHECK(actions.Down("Jump"));
		Input::Update();
		CHECK(actions.Pressed("Jump"));
		CHECK_FALSE(actions.Down("Jump"));
		ReleaseAll();

		// The gamepad: stick up is "Vertical" +, the south button jumps.
		Pad(true, { GamepadButton::A }, 0.0f, -1.0f, GamepadType::PlayStation);
		CHECK(actions.Axis("Vertical") == doctest::Approx(1.0f));
		CHECK(actions.Down("Jump"));
		CHECK(InputActions::BindingName({ InputBinding::Kind::PadButton, static_cast<int>(GamepadButton::A), 1.0f }) == "Pad Cross");   // PlayStation names
		Pad(true, {}, 0.0f, 0.0f, GamepadType::Xbox);
		CHECK(InputActions::BindingName({ InputBinding::Kind::PadButton, static_cast<int>(GamepadButton::A), 1.0f }) == "Pad A");
		ReleaseAll();

		CHECK(InputActions::BindingName({ InputBinding::Kind::Key, static_cast<int>(Key::A), -1.0f }) == "A (-)");
		CHECK(InputActions::KeyName(Key::Space) == "Space");
		CHECK(InputActions::KeyName(Key::F5) == "F5");

		// Saved and loaded; an unknown file keeps nothing.
		InputMapping* jump = actions.Find("Jump");
		REQUIRE(jump);
		jump->Bindings.push_back({ InputBinding::Kind::Key, static_cast<int>(Key::Enter), 1.0f });
		InputActions copy;
		REQUIRE(copy.Load(actions.Save()));
		REQUIRE(copy.Find("Jump"));
		CHECK(copy.Find("Jump")->Bindings.size() == jump->Bindings.size());
		CHECK(copy.Find("Vertical")->IsAxis);
		CHECK(copy.Find("Vertical")->Bindings.back().Scale == doctest::Approx(-1.0f));
		CHECK_FALSE(copy.Load(nlohmann::json::object({ { "format", "Other" } })));
		CHECK(copy.Find("Jump"));   // unchanged
	}
}
