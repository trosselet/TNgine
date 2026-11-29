#ifndef LUA_COMMON_H__INCLUDED
#define LUA_COMMON_H__INCLUDED

// Private header of the scripting module (sol2 / Lua types). Never include it from engine or game code.

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <sol/sol.hpp>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "ScriptEngine.h"

namespace TNgine
{
	struct ScriptEngine::Impl
	{
		sol::state Lua;
	};

	// Runtime state of one entity's script (lives in the scene registry).
	struct ScriptInstanceComponent
	{
		std::string Path;
		uint32 Version = 0;
		sol::environment Env;
		sol::table InitialValues;   // variables right after the file ran (hot reload diffing)
		sol::protected_function OnUpdate;
		sol::protected_function OnDestroy;
		bool Failed = false;
	};

	// LuaBindings.cpp
	void RegisterLuaBindings(sol::state& lua, ScriptEngine& engine);
}

#endif // !LUA_COMMON_H__INCLUDED
