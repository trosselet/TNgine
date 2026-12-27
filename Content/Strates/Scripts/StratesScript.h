#pragma once

#include <ScriptAPI/Script.h>

#include <Game/Session/GameSession.h>

// Base of the scripts of Strates: finds the game being played and what the executable lends.
class StratesScript : public TNgine::Script
{
protected:
	Strates::GameServices* Services() const { return GetScene().GetRegistry().ctx().find<Strates::GameServices>(); }
	Strates::GameSession* Session() const;   // null until WorldScript has started
};
