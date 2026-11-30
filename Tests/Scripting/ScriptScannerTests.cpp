#include <algorithm>
#include <filesystem>
#include <fstream>

#include <doctest/doctest.h>

#include <ScriptFieldScanner.h>
#include <ScriptAPI/Script.h>
#include <Scripting/ScriptEngine.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::HeaderTool;

namespace
{
	const ScannedClass* Find(const ScanResult& result, const std::string& name)
	{
		auto it = std::find_if(result.Classes.begin(), result.Classes.end(), [&](const ScannedClass& c) { return c.Name == name; });
		return it == result.Classes.end() ? nullptr : &*it;
	}

	std::vector<std::string> Keys(const ScannedClass& cls)
	{
		std::vector<std::string> keys;
		for (const ScannedField& f : cls.Fields) keys.push_back(f.Key);
		return keys;
	}

	constexpr const char* kPlayer = R"cpp(
#include <ScriptAPI/Script.h>
#define SOMETHING(x) class Fake : public Script { public: float NotMe; };

// class Commented : public Script { public: float Nope = 1; };
class Player : public TNgine::Script
{
public:
	float Speed = 4.0f;                       // shown
	TNGINE_FIELD(Range(0, 20)) float Jump = 6.5f;
	int Lives = 3, Coins{ 0 };
	bool Grounded = false;
	glm::vec3 Target = glm::vec3(1.0f, 2.0f, 3.0f);
	glm::vec3 TrailColor = { 1, 0, 0 };
	Entity Follow;
	TNgine::Entity Other;
	TNGINE_HIDE() float Debug = 0.0f;
	static float Shared;
	const float Max = 1.0f;
	float* Pointer = nullptr;
	float Array[3] = {};
	std::vector<float> List;
	std::string Name = "player";

	enum class Mode { Walk, Run };
	struct Stats { float Hidden = 1.0f; } Stats;

	Player() : m_Health(100.0f) {}
	void OnUpdate(float dt) override
	{
		float local = dt;   // not a member
		(void)local;
	}
	float GetHealth() const { return m_Health; }
	void Declared(int a);

protected:
	TNGINE_FIELD(Color) glm::vec3 m_Tint{ 1.0f };

private:
	TNGINE_FIELD(Speed(0.5f)) float m_Health = 100.0f;
	float m_Timer = 0.0f;
	TNGINE_FIELD() double m_Unsupported;
};
TNGINE_SCRIPT(Player)

struct Enemy final : Player
{
	float Aggro = 1.0f;   // struct: public by default
private:
	float m_Secret = 0.0f;
};
TNGINE_SCRIPT(Enemy)

class Helper { public: float NotAScript = 0.0f; };
)cpp";
}

TEST_SUITE("Scripting")
{
	TEST_CASE("Script scanner: public members, TNGINE_FIELD, TNGINE_HIDE, unsupported things skipped")
	{
		ScanResult result;
		ScanSource(kPlayer, "Player.cpp", result);

		const ScannedClass* player = Find(result, "Player");
		REQUIRE(player);
		CHECK(player->Base == "Script");
		CHECK(Keys(*player) == std::vector<std::string>{ "Speed", "Jump", "Lives", "Coins", "Grounded", "Target", "TrailColor", "Follow", "Other", "Name", "Tint", "Health" });

		auto field = [&](const std::string& key) { return *std::find_if(player->Fields.begin(), player->Fields.end(), [&](const ScannedField& f) { return f.Key == key; }); };
		CHECK(field("Speed").Kind == "Float");
		CHECK(field("Jump").Min == "0");
		CHECK(field("Jump").Max == "20");
		CHECK(field("Lives").Kind == "Int");
		CHECK(field("Grounded").Kind == "Bool");
		CHECK(field("Target").Kind == "Vec3");
		CHECK(field("TrailColor").Kind == "Color");   // by its name
		CHECK(field("Tint").Kind == "Color");         // by the option
		CHECK(field("Follow").Kind == "Entity");
		CHECK(field("Other").Kind == "Entity");
		CHECK(field("Name").Kind == "String");
		CHECK(field("Tint").Member == "m_Tint");
		CHECK(field("Health").Speed == "0.5f");
		CHECK(field("Health").Line > 0);

		// Not a script, commented out, or inside a #define: nothing.
		CHECK_FALSE(Find(result, "Commented"));
		CHECK_FALSE(Find(result, "Fake"));
		CHECK(Find(result, "Helper") == nullptr);   // no base class

		// Derived script: its own public members; the base's come through the base's macro.
		const ScannedClass* enemy = Find(result, "Enemy");
		REQUIRE(enemy);
		CHECK(enemy->Base == "Player");
		CHECK(Keys(*enemy) == std::vector<std::string>{ "Aggro" });

		CHECK(result.Registered == std::vector<std::string>{ "Player", "Enemy" });
		// TNGINE_FIELD on an unsupported type is reported.
		REQUIRE(result.Warnings.size() == 1);
		CHECK(result.Warnings[0].find("m_Unsupported") != std::string::npos);
		CHECK(result.Warnings[0].find("Player.cpp(") == 0);
	}

	TEST_CASE("Script scanner: generated header")
	{
		ScanResult result;
		ScanSource(kPlayer, "Player.cpp", result);
		ScanSource("class Templated; TNGINE_SCRIPT(Orphan)", "Orphan.cpp", result);
		const std::string header = GenerateHeader(result);

		CHECK(header.find("#define TNGINE_GENERATED_FIELDS_Player(self, fields)") != std::string::npos);
		CHECK(header.find("fields.Float(\"Speed\", self.Speed);") != std::string::npos);
		CHECK(header.find("fields.Float(\"Jump\", self.Jump, static_cast<float>(0), static_cast<float>(20));") != std::string::npos);
		CHECK(header.find("fields.Float(\"Health\", self.m_Health, static_cast<float>(0), static_cast<float>(0), static_cast<float>(0.5f));") != std::string::npos);
		CHECK(header.find("fields.Color(\"Tint\", self.m_Tint);") != std::string::npos);
		CHECK(header.find("fields.EntityRef(\"Follow\", self.Follow);") != std::string::npos);
		// Enemy expands Player's fields first.
		CHECK(header.find("#define TNGINE_GENERATED_FIELDS_Enemy(self, fields) \\\n\tTNGINE_GENERATED_FIELDS_Player(self, fields)") != std::string::npos);
		// A registered class that was not found still gets its (empty) macro.
		CHECK(header.find("#define TNGINE_GENERATED_FIELDS_Orphan(self, fields)\n") != std::string::npos);
		CHECK(header.find("Helper") == std::string::npos);
	}

	TEST_CASE("Script fields: keys and labels")
	{
		CHECK(FieldKey("m_Health") == "Health");
		CHECK(FieldKey("_speed") == "speed");
		CHECK(FieldKey("Speed") == "Speed");
		CHECK(ScriptFieldLabel("JumpSpeed") == "Jump Speed");
		CHECK(ScriptFieldLabel("GroundY") == "Ground Y");
		CHECK(ScriptFieldLabel("HDRColor") == "HDR Color");
		CHECK(ScriptFieldLabel("leg2") == "Leg 2");
		CHECK(ScriptFieldLabel("spawn_height") == "Spawn height");
	}

	TEST_CASE("New scripts: class names, template, created in the source folder and found")
	{
		CHECK(ScriptEngine::IsValidClassName("Door"));
		CHECK(ScriptEngine::IsValidClassName("_Enemy2"));
		CHECK_FALSE(ScriptEngine::IsValidClassName(""));
		CHECK_FALSE(ScriptEngine::IsValidClassName("2Fast"));
		CHECK_FALSE(ScriptEngine::IsValidClassName("My Door"));
		CHECK_FALSE(ScriptEngine::IsValidClassName("Script"));

		// The template is a script the header tool understands.
		ScanResult result;
		ScanSource(ScriptEngine::ScriptTemplate("Door"), "Door.cpp", result);
		REQUIRE(result.Classes.size() == 1);
		CHECK(result.Classes[0].Name == "Door");
		CHECK(result.Classes[0].Base == "Script");
		CHECK(result.Registered == std::vector<std::string>{ "Door" });
		REQUIRE(result.Classes[0].Fields.size() == 1);
		CHECK(result.Classes[0].Fields[0].Key == "Speed");

		Tests::TempDirectory dir;
		const std::filesystem::path scripts = dir.Path / "Scripts";
		std::filesystem::create_directories(scripts);
		ScriptEngine engine;
		engine.SetHotReloadEnabled(false);
		ScriptModuleDesc desc;
		desc.Name = "NoSuchModule";
		desc.Directory = dir.Path.generic_string();
		desc.SourceDirectory = scripts.generic_string();
		CHECK_FALSE(engine.LoadModule(desc));   // no library: scripts can still be written
		engine.ClearErrors();

		std::string path, error;
		REQUIRE(engine.CreateScript("Door", &path, &error));
		CHECK(std::filesystem::exists(scripts / "Door.cpp"));
		CHECK(engine.FindScriptSource("Door") == (scripts / "Door.cpp").generic_string());
		CHECK(engine.FindScriptSource("Window").empty());

		CHECK_FALSE(engine.CreateScript("Door", nullptr, &error));   // exists
		CHECK(error.find("exists") != std::string::npos);
		CHECK_FALSE(engine.CreateScript("Bad Name", nullptr, &error));

		// Registered in another file under another name: found by its TNGINE_SCRIPT.
		std::ofstream(scripts / "Misc.cpp") << "class Lamp : public Script {};\nTNGINE_SCRIPT( Lamp )\n";
		CHECK(engine.FindScriptSource("Lamp") == (scripts / "Misc.cpp").generic_string());
		CHECK_FALSE(engine.CreateScript("Lamp", nullptr, &error));

		// No source folder (live coding off): nothing is written.
		ScriptEngine off;
		CHECK_FALSE(off.CreateScript("Door", nullptr, &error));
	}
}
