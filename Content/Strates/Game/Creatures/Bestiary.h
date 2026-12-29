#pragma once

#include <functional>
#include <string_view>

#include "Creature.h"

namespace Strates
{
	// Where and when a kind of creature may appear.
	struct Place
	{
		const std::string& Country;     // the biome's key
		float Night = 0.0f;
		float Lamp = 0.0f, Sky = 0.0f;  // light there, 0..1
		bool Restless = false;          // on such a night (Session/Omens.h)
		float Height = 64.0f;           // of its ground
		std::string_view Ground = "";   // the block it stands on
	};

	constexpr float kHeights = 100.0f;   // from there up, those of the summits

	struct CreatureKind
	{
		std::string Key, Name;
		int Most = 4;                                   // around the player
		float Width = 0.8f, Height = 0.8f;              // the room it needs
		std::function<bool(const Place&)> Likes;
		std::function<std::unique_ptr<Creature>()> Make;
		int Realm = 0;                                  // the world it lives in
		std::string Bell;                               // the item that calls it, if any
		float Chance = 1.0f;                            // under 1: seldom seen
		float Highest = 1e6f;                           // its bell is not answered above this height
		bool Hostile = false;                           // comes in numbers on a Restless Night
		bool Swims = false;                             // appears in the water
		std::string Dwells;                             // the ground it lives on, where it comes first; empty: any
	};

	// Every kind of creature. Their tiles are painted here: before the texture is built.
	std::vector<CreatureKind> MakeBestiary(TileSet& tiles);
	void AddFarKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);   // those of the far countries (FarBestiary.cpp)
	void AddCasters(std::vector<CreatureKind>& kinds, TileSet& tiles);    // those that strike from afar (Casters.cpp)
	void AddSeaKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddHollowKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddReefKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddNightKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddHeightKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddRaiders(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddKilnKinds(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddUnfired(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddOldGeode(std::vector<CreatureKind>& kinds, TileSet& tiles);
	void AddWaningCrown(std::vector<CreatureKind>& kinds, TileSet& tiles);
}
