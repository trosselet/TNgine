#ifndef SCRIPT_FIELD_SCANNER_H__INCLUDED
#define SCRIPT_FIELD_SCANNER_H__INCLUDED

// Finds the variables a script shows in the editor, from its C++ source (C++ has no reflection:
// like Unreal's header tool, the script module's sources are read at build time):
//
//   class Player : public Script
//   {
//   public:
//       float Speed = 4.0f;                          // public: shown
//       TNGINE_FIELD(Range(0, 20)) float Jump = 6;   // options: Range(min, max), Speed(drag), Color
//       TNGINE_HIDE() bool Debug = false;            // public but not shown
//   private:
//       TNGINE_FIELD() float m_Health = 100.0f;      // private: shown because of the macro
//       float m_Timer = 0.0f;                        // private: not shown
//   };
//
// Supported types: float, int, bool, glm::vec3 (a colour with Color, or a name ending in Color), Entity.
// The result is one macro per script class (TNGINE_GENERATED_FIELDS_<Class>), used by TNGINE_SCRIPT.

#include <string>
#include <string_view>
#include <vector>

namespace TNgine::HeaderTool
{
	struct ScannedField
	{
		std::string Member;     // m_Health
		std::string Key;        // Health: saved values and labels (m_ / _ prefixes dropped)
		std::string Kind;       // Float, Int, Bool, Vec3, Color, Entity
		std::string Min, Max;   // C++ expressions, empty: none
		std::string Speed;
		int Line = 0;
	};

	struct ScannedClass
	{
		std::string Name;
		std::string Base;       // last name of the first base class ("Script", or another script)
		std::string File;
		std::vector<ScannedField> Fields;
	};

	struct ScanResult
	{
		std::vector<ScannedClass> Classes;     // every class with a base class
		std::vector<std::string> Registered;   // TNGINE_SCRIPT(X) names
		std::vector<std::string> Warnings;     // "file(line): warning: ..."
	};

	void ScanSource(std::string_view source, const std::string& file, ScanResult& result);

	// The header force-included in every file of the script module.
	std::string GenerateHeader(const ScanResult& result);

	// "m_JumpSpeed" -> "JumpSpeed": the key of saved values (labels: ScriptFieldLabel in Script.h).
	std::string FieldKey(std::string_view member);
}

#endif // !SCRIPT_FIELD_SCANNER_H__INCLUDED
