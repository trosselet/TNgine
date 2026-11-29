#include <doctest/doctest.h>

#include <Scene/SceneSerializer.h>
#include <Scripting/ScriptEngine.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;
using Json = SceneSerializer::Json;

namespace
{
	class Turret : public Script
	{
	public:
		float Range = 12.0f;
		int Ammo = 30;
		bool Armed = true;
		glm::vec3 Aim = { 0.0f, 0.0f, 1.0f };
		glm::vec3 Tint = { 1.0f, 0.5f, 0.0f };

		void OnFields(ScriptFields& fields) override
		{
			fields.Float("Range", Range, 0.0f, 50.0f);
			fields.Int("Ammo", Ammo, 0, 100);
			fields.Bool("Armed", Armed);
			fields.Vec3("Aim", Aim);
			fields.Color("Tint", Tint);
		}
	};
}

TEST_SUITE("Scripting")
{
	TEST_CASE("Script fields: declared with pointers into the script, ranges kept")
	{
		Turret turret;
		ScriptFields fields;
		turret.OnFields(fields);
		REQUIRE(fields.Items().size() == 5);
		CHECK(fields.Items()[0].Name == "Range");
		CHECK(fields.Items()[0].Type == ScriptFieldType::Float);
		CHECK(fields.Items()[0].Value == &turret.Range);
		CHECK(fields.Items()[0].Max == doctest::Approx(50.0f));
		CHECK(fields.Items()[1].Type == ScriptFieldType::Int);
		CHECK(fields.Items()[4].Type == ScriptFieldType::Color);

		// A plain script has none.
		Script plain;
		ScriptFields none;
		plain.OnFields(none);
		CHECK(none.Items().empty());
	}

	TEST_CASE("Script fields: saved values are applied by name and type")
	{
		Turret turret;
		ScriptFields fields;
		turret.OnFields(fields);

		std::unordered_map<std::string, ScriptValue> values;
		values["Range"] = { ScriptValue::Kind::Number, glm::vec4(3.5f, 0, 0, 0) };
		values["Ammo"] = { ScriptValue::Kind::Number, glm::vec4(7.6f, 0, 0, 0) };   // rounded
		values["Armed"] = { ScriptValue::Kind::Bool, glm::vec4(0.0f) };
		values["Aim"] = { ScriptValue::Kind::Vector, glm::vec4(1.0f, 2.0f, 3.0f, 0.0f) };
		values["Gone"] = { ScriptValue::Kind::Number, glm::vec4(99.0f) };            // no such field: ignored
		ScriptEngine::ApplyValues(fields, values);

		CHECK(turret.Range == doctest::Approx(3.5f));
		CHECK(turret.Ammo == 8);
		CHECK_FALSE(turret.Armed);
		CHECK(Near(turret.Aim, { 1.0f, 2.0f, 3.0f }));
		CHECK(Near(turret.Tint, { 1.0f, 0.5f, 0.0f }));   // not set: default kept
	}

	TEST_CASE("Script fields: values are saved with the scene")
	{
		SceneSerializerContext context;
		Scene scene;
		Entity turret = scene.CreateEntity("Turret");
		auto& script = turret.AddComponent<ScriptComponent>("Turret");
		script.Values["Range"] = { ScriptValue::Kind::Number, glm::vec4(3.5f, 0, 0, 0) };
		script.Values["Armed"] = { ScriptValue::Kind::Bool, glm::vec4(0.0f) };
		script.Values["Aim"] = { ScriptValue::Kind::Vector, glm::vec4(1.0f, 2.0f, 3.0f, 0.0f) };

		const Json saved = SceneSerializer::Save(scene, context);
		const Json& fields = saved["entities"][0]["components"]["Script"]["fields"];
		CHECK(fields["Armed"] == false);
		CHECK(fields["Aim"].size() == 3);

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		Entity copy = loaded.FindEntityByName("Turret");
		REQUIRE(copy);
		const auto& values = copy.GetComponent<ScriptComponent>().Values;
		REQUIRE(values.size() == 3);
		CHECK(values.at("Range").Type == ScriptValue::Kind::Number);
		CHECK(values.at("Range").Data.x == doctest::Approx(3.5f));
		CHECK(values.at("Armed").Type == ScriptValue::Kind::Bool);
		CHECK(values.at("Armed").Data.x == 0.0f);
		CHECK(values.at("Aim").Type == ScriptValue::Kind::Vector);
		CHECK(Near(glm::vec3(values.at("Aim").Data), { 1.0f, 2.0f, 3.0f }));

		// No values: no "fields" key (files stay as they were).
		Scene bare;
		bare.CreateEntity("Plain").AddComponent<ScriptComponent>("Rotator");
		CHECK_FALSE(SceneSerializer::Save(bare, context)["entities"][0]["components"]["Script"].contains("fields"));
	}
}
