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

	TEST_CASE("Script fields: entity references (applied by UUID, saved, follow copies)")
	{
		class Door : public Script
		{
		public:
			Entity Handle;
			Entity Key;
			void OnFields(ScriptFields& fields) override
			{
				fields.EntityRef("Handle", Handle);
				fields.EntityRef("Key", Key);
			}
		};

		SceneSerializerContext context;
		Scene scene;
		Entity door = scene.CreateEntity("Door");
		Entity handle = scene.CreateEntity("Handle", door);
		Entity key = scene.CreateEntity("Key");
		auto& script = door.AddComponent<ScriptComponent>("Door");
		ScriptValue toHandle;
		toHandle.Type = ScriptValue::Kind::Entity;
		toHandle.Id = handle.GetUUID();
		ScriptValue toKey = toHandle;
		toKey.Id = key.GetUUID();
		script.Values["Handle"] = toHandle;
		script.Values["Key"] = toKey;

		// Applied by UUID; read back as UUIDs.
		Door instance;
		ScriptFields fields;
		instance.OnFields(fields);
		ScriptEngine::ApplyValues(fields, script.Values, &scene);
		CHECK(instance.Handle == handle);
		CHECK(instance.Key == key);
		CHECK(ScriptEngine::ReadValue(fields.Items()[0]).Id == handle.GetUUID());
		ScriptEngine::ApplyValues(fields, script.Values);   // no scene: none
		CHECK_FALSE(instance.Handle.IsValid());

		// Saved as { "entity": "<uuid>" }.
		const Json saved = SceneSerializer::Save(scene, context);
		const Json& json = saved["entities"][0]["components"]["Script"]["fields"]["Key"];
		CHECK(json["entity"] == std::to_string(key.GetUUID()));
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		const auto& values = loaded.FindEntityByName("Door").GetComponent<ScriptComponent>().Values;
		CHECK(values.at("Key").Type == ScriptValue::Kind::Entity);
		CHECK(values.at("Key").Id == key.GetUUID());

		// A copy's references to its own entities follow the copy; others stay.
		Entity copy = SceneSerializer::Duplicate(scene, door, context);
		REQUIRE(copy);
		const auto& copied = copy.GetComponent<ScriptComponent>().Values;
		REQUIRE(copy.GetChildren().size() == 1);
		CHECK(copied.at("Handle").Id == scene.Wrap(copy.GetChildren()[0]).GetUUID());
		CHECK(copied.at("Handle").Id != handle.GetUUID());
		CHECK(copied.at("Key").Id == key.GetUUID());
	}

	TEST_CASE("Script fields: text (asset paths), saved as JSON strings")
	{
		class Speaker : public Script
		{
		public:
			std::string Sound = "Audio://a.wav";
			void OnFields(ScriptFields& fields) override { fields.String("Sound", Sound); }
		};
		Speaker speaker;
		ScriptFields fields;
		speaker.OnFields(fields);
		CHECK(ScriptEngine::ReadValue(fields.Items()[0]).Text == "Audio://a.wav");
		ScriptValue value;
		value.Type = ScriptValue::Kind::Text;
		value.Text = "Audio://b.wav";
		ScriptEngine::ApplyValues(fields, { { "Sound", value } });
		CHECK(speaker.Sound == "Audio://b.wav");

		SceneSerializerContext context;
		Scene scene;
		scene.CreateEntity("S").AddComponent<ScriptComponent>("Speaker").Values["Sound"] = value;
		const Json saved = SceneSerializer::Save(scene, context);
		CHECK(saved["entities"][0]["components"]["Script"]["fields"]["Sound"] == "Audio://b.wav");
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		const auto& values = loaded.FindEntityByName("S").GetComponent<ScriptComponent>().Values;
		CHECK(values.at("Sound").Type == ScriptValue::Kind::Text);
		CHECK(values.at("Sound").Text == "Audio://b.wav");
	}

	TEST_CASE("Several scripts on one entity: slots, saved, copied")
	{
		ScriptComponent scripts;
		CHECK(scripts.Count() == 1);
		scripts.Add("Roller");          // the empty first slot takes it
		CHECK(scripts.ClassName == "Roller");
		scripts.Add("ImpactSound");
		scripts.Add("Mover");
		REQUIRE(scripts.Count() == 3);
		CHECK(scripts.ClassAt(1) == "ImpactSound");
		CHECK(scripts.HasClass("Mover"));
		CHECK_FALSE(scripts.HasClass("Bob"));
		scripts.RemoveAt(1);
		CHECK(scripts.Count() == 2);
		CHECK(scripts.ClassAt(1) == "Mover");
		scripts.RemoveAt(0);            // the next one moves up
		CHECK(scripts.ClassName == "Mover");
		CHECK(scripts.Count() == 1);

		// Saved with their own values; entity references inside a copy follow it.
		SceneSerializerContext context;
		Scene scene;
		Entity door = scene.CreateEntity("Door");
		Entity handle = scene.CreateEntity("Handle", door);
		auto& component = door.AddComponent<ScriptComponent>("Opener");
		component.Values["Speed"] = { ScriptValue::Kind::Number, glm::vec4(2.0f, 0, 0, 0) };
		component.Add("Locker");
		ScriptValue toHandle;
		toHandle.Type = ScriptValue::Kind::Entity;
		toHandle.Id = handle.GetUUID();
		component.ValuesAt(1)["Target"] = toHandle;

		const Json saved = SceneSerializer::Save(scene, context);
		CHECK(saved["entities"][0]["components"]["Script"]["more"][0]["class"] == "Locker");
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		const auto& copy = loaded.FindEntityByName("Door").GetComponent<ScriptComponent>();
		REQUIRE(copy.Count() == 2);
		CHECK(copy.ClassAt(1) == "Locker");
		CHECK(copy.ValuesAt(0).at("Speed").Data.x == doctest::Approx(2.0f));
		CHECK(copy.ValuesAt(1).at("Target").Id == handle.GetUUID());

		Entity duplicate = SceneSerializer::Duplicate(scene, door, context);
		const auto& dup = duplicate.GetComponent<ScriptComponent>();
		REQUIRE(dup.Count() == 2);
		CHECK(dup.ValuesAt(1).at("Target").Id == scene.Wrap(duplicate.GetChildren()[0]).GetUUID());
	}
}
