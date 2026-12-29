#pragma once

#include <array>
#include <map>
#include <memory>
#include <optional>

#include <Game/Blocks/BlockRegistry.h>
#include <Game/Creatures/Population.h>
#include <Game/Items/Recipe.h>
#include <Game/Player/Player.h>
#include <Game/Creatures/Volley.h>
#include <Game/Progress/Atlas.h>
#include <Game/Progress/NearMap.h>
#include <Game/Progress/Pins.h>
#include <Game/Progress/Callings.h>
#include <Game/Progress/Errands.h>
#include <Game/Generation/FoldGenerator.h>
#include <Game/Generation/KilnGenerator.h>
#include <Game/Progress/Guide.h>
#include <Game/Progress/Journal.h>
#include <Game/Progress/Talents.h>
#include <Game/Progress/Reminders.h>
#include <Game/Progress/Tips.h>
#include <Game/Vehicles/Fleet.h>
#include <Game/Vehicles/Ziplines.h>
#include <Game/Meshing/Outline.h>
#include <Game/Player/Figure.h>
#include <Game/World/RandomTicks.h>
#include <Game/World/SnowCover.h>
#include <Game/World/WorldStreamer.h>

#include "Angling.h"
#include "DayCycle.h"
#include "Freight.h"
#include "StorageNetwork.h"
#include "GameServices.h"
#include <Game/Items/Trash.h>
#include "Burden.h"
#include "DangerMarks.h"
#include "Debris.h"
#include "HandView.h"
#include "Delve.h"
#include "Herds.h"
#include "Lodgings.h"
#include "Practice.h"
#include "Scarecrows.h"
#include "LostBags.h"
#include "Omens.h"
#include "Siege.h"
#include "Weather.h"

namespace Strates
{
	// One of the worlds of a game: its land, and what is kept of it. The first is the Terraces, the second
	// the Upper Fold, the third the Kiln.
	struct Realm
	{
		std::string Suffix;                  // of its folder and of its values in the save; the first has none
		std::unique_ptr<WorldStorage> Storage;
		std::unique_ptr<WorldGenerator> Land;
		std::map<std::array<int, 3>, Inventory> Shelves;
		Scarecrows Watch;
		using Written = std::map<std::array<int, 3>, std::string>;
		Written Notes;                       // what is written on the signs
		Written Ways;                        // the Travel Stones it knows, and their names
		Atlas Map;
		Pins Marks;                          // on the map
		Freight Goods;                       // what its machines do
		Fleet Vehicles;
		Ziplines Ropes;
		LostBags Lost;                       // where one fainted
		Herds Kept;                          // around its troughs
		Lodgings Homes;                      // the houses, and who came to live there
	};

	// Where one looks from: the eyes of who plays, behind them, or in front.
	enum class Look { Eyes, Behind, Front };

	// A game being played: the world, who is in it, and its save. The scripts drive it; it knows nothing
	// of the engine.
	class GameSession
	{
	public:
		GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder, ISounds* sounds = nullptr);
		~GameSession();   // saves

		// False while the ground under the player is still loading: nothing moves.
		bool Update(const PlayerIntent& intent, float dt);
		// The view of the player, for the renderer.
		FrameView View(float fovY) const;
		Look LooksFrom() const { return m_Look; }
		void SetViewDistance(int columns);
		void SetLook(Look look) { m_Look = look; }
		Trash& Rubbish() { return m_Trash; }
		const Practice& Drills() const { return m_Practice; }
		const Burden& Carried() const { return m_Burden; }
		void ToggleDangers();                                             // of where creatures can come
		const DangerMarks& Dangers() const { return m_Dangers; }
		void Save();

		World& GetWorld() { return m_World; }
		Player& GetPlayer() { return m_Player; }
		const Player& GetPlayer() const { return m_Player; }
		DayCycle& Day() { return m_Day; }
		const BlockRegistry& Blocks() const { return m_Blocks; }
		const ItemRegistry& Items() const { return m_Items; }
		const RecipeBook& Recipes() const { return m_Recipes; }
		const Guide& Help() const { return *m_Guide; }
		// What can be made at a station; with a Pedlar, what it has today.
		std::vector<const Recipe*> Offers(Station station) const;
		const TileSet& Tiles() const { return m_Tiles; }
		const WorldStreamer& Streamer() const { return *m_Streamer; }
		std::string BiomeName() const;
		Population& Creatures() { return *m_Creatures; }
		float SinceFainted() const { return m_SinceFainted; }   // seconds
		// Who is being talked to, and what they ask.
		const Giver& Talking() const { return m_Talking; }
		// The one who lives in a house, and is spoken to.
		std::string HostName() const { return Here().Homes.TitleOf(m_Host); }
		int HostUntilMore() const { return Here().Homes.UntilMore(m_Host); }
		void Traded() { Here().Homes.Traded(m_Host); }
		Errands& Asked() { return m_Errands; }
		// Ends the errand of who is being talked to, when it is done, and gives the thanks.
		bool FinishErrand();
		std::string Describe(const Errand& errand) const;
		// The middle of a hamlet, by its square.
		std::optional<glm::ivec3> HamletIn(glm::ivec2 square) const { return m_Realms[0].Land->HamletIn(square.x, square.y); }
		std::optional<glm::ivec3> NearestHamlet() const { return Here().Land->NearestHamlet(m_Player.GetBody().Position); }
		Angling& Line() { return m_Angling; }
		// What is written on the sign there; empty without one.
		std::string NoteAt(const glm::ivec3& at) const;
		void Write(const glm::ivec3& at, const std::string& text) { Here().Notes[{ at.x, at.y, at.z }] = text; }
		// The Travel Stones known in this world, and what they are called.
		const Realm::Written& Ways() const { return Here().Ways; }
		void NameWay(const glm::ivec3& stone, const std::string& name) { Here().Ways[{ stone.x, stone.y, stone.z }] = name; }
		// Leaves for one of them. False, and a word about it, when one cannot now.
		static constexpr float kWayWarmth = 12.0f;
		bool TakeWay(const glm::ivec3& stone);
		// The storage network that goes through a block, or the chests around a work station; as they were a
		// moment ago at most.
		static constexpr float kNearChests = 8.0f;
		StorageNetwork& NetworkAt(const glm::ivec3& at);
		Freight& Goods() { return Here().Goods; }
		Fleet& Vehicles() { return Here().Vehicles; }
		Tips& Advice() { return m_Tips; }
		Reminders& Kept() { return m_Kept; }                             // the recipes kept in view
		// What one of them takes, and what there is of it in the bag and the chests around.
		std::vector<Reminders::Need> NeedsOf(const Recipe& recipe);
		const Journal& Goals() const { return m_Journal; }
		void Engraved() { m_Journal.Note(Deed::Engrave, ""); }
		void Repaired() { if (m_Sounds) m_Sounds->PlayHere(Sound::Strike, 0.4f, 1.6f); }
		void Upgraded() { m_Journal.Note(Deed::Upgrade, ""); }
		// The great ruin nearby, if there is one.
		std::optional<Site> NearestSite() const { return Here().Land->NearestSite(m_Player.GetBody().Position); }
		std::optional<Site> SiteIn(const glm::ivec2& square) const { return Here().Land->SiteIn(square.x, square.y); }
		const Weather& Sky() const { return *m_Weather; }
		// What kind of night it is; None by day, and in the other worlds.
		Omen Tonight() const { return m_Here == 0 ? m_Omens.Now(m_Day.Day, m_Day.Time) : Omen::None; }
		const Siege& Raid() const { return m_Siege; }
		int Beaten() const { return m_Beaten; }   // night creatures, since this Restless Night began
		static constexpr int kToBeat = 5;
		float SinceHit() const { return m_SinceHit; }   // since it last struck a creature, seconds
		bool HitFell() const { return m_HitFell; }      // and that one fell
		const Atlas& Map() const { return Here().Map; }
		// The land close by, for the small map. Looked at only while it is asked for.
		const NearMap& Around() { m_SinceAround = 0.0f; return m_Around; }
		const Pins& Marks() const { return Here().Marks; }
		void Mark(const glm::ivec2& at, float reach) { if (!Here().Marks.Toggle(at, reach)) Tell("No more than " + std::to_string(Pins::kMost) + " marks: take one away first"); }
		const glm::vec3& Camp() const { return m_Camp; }
		const LostBags& Lost() const { return Here().Lost; }
		bool CampIsHere() const { return m_CampRealm == m_Here; }
		int WhichRealm() const { return m_Here; }
		// Goes to the other world, near the same place. `gate`: comes out of a Portal Stone or a Kiln Gate, made if need be.
		void Travel(int realm, const glm::vec3& to, bool gate);
		// What is kept on the shelf that stands there.
		// Says something at the top of the view, for a moment.
		void Tell(std::string notice) { m_Notice = std::move(notice); m_NoticeAge = 0.0f; }
		// The chests close to someone who stands there, the closest first.
		std::vector<Inventory*> ChestsBy(const glm::vec3& at);
		// Sends what is in the bag, but not on the belt, to the chests near by that hold some already.
		void PutAway();
		Inventory& ShelfAt(const glm::ivec3& at) { return KeptAt(Here(), at); }
		const Callings& Learnt() const { return m_Callings; }
		const Talents& Gifts() const { return m_Talents; }
		// Takes a talent. In the place of the other of its pair, that costs an Upgrade Salt.
		bool CanTake(std::size_t talent) const;
		bool Take(std::size_t talent);
		// The last thing worth telling, and for how long it has been told.
		const std::string& Notice() const { return m_Notice; }
		float NoticeAge() const { return m_NoticeAge; }

	private:
		void Restore(const WorldStorage::Values& values);
		void Live(float dt);                 // warmth, breath, fainting
		PlayerIntent Fight(PlayerIntent intent, float dt);
		void Shoot();                        // what the player just threw, and the arrows it finds again
		void Blast(const glm::vec3& at, const Shot& shot);
		void FollowVein();
		void TakeRightTool();                // R: the best thing of the bag for what one looks at
		void PickAimed();                    // the block looked at comes in hand, from the bag
		void Cut(const glm::ivec3& at, const Block& trunk);   // with an axe: the whole tree comes down
		void BringDown();                    // what is cut, a little each frame
		void Feel(const PlayerIntent& intent, float dt);   // what one sees and feels of what is done
		Debris::Look ChipsOf(const Block& block, std::uint8_t meta, const glm::ivec3& at, float size) const;   // what flies off a block there
		void Struck(const Creature& who);
		bool CallRaid();
		struct Stronghold { glm::ivec3 At; const char* What; };
		std::optional<Stronghold> Defended() const;   // the hearth of a hamlet, or a door in a village of the player's, when one is near                     // on the hamlet one is in
		void Defend(float dt);
		void Watch(float dt);                // the nights that are not like the others
		Fall Falling(int x, int z, int y) const;   // out of the sky there: snow on the heights
		float Might(float share) const;      // what multiplies its blows, or its shots
		void WakeAtCamp();
		void Give(const Drop& drop);
		void AnswerBell();
		void Haul(float dt);                 // the machines, and those they carry
		PlayerIntent Collect(PlayerIntent intent);   // the use button on a loaded conveyor takes what is there
		void Spray(float dt);                       // the foam at the foot of a waterfall nearby
		void LookOut(const glm::ivec3& lens);   // the land around goes on the map
		void Settle(float dt);               // the Tierfolk of the hamlet nearby
		Waters WatersAt(const glm::ivec3& at) const;
		void Fish(float dt);
		void Parry(const Vitals::Catch& caught);   // what its shield took
		float Room(const glm::vec3& from, const glm::vec3& way, float most) const;   // how far one can step back that way
		glm::vec3 Hand() const;              // where the line is held
		void Ward(const PlayerIntent& intent);   // the reliquaries: who keeps them, and when they give way
		// The use button on a creature: feeds it, rides it, or talks to it. Gives back what is left to do.
		PlayerIntent Meet(PlayerIntent intent);
		void Dismount();
		PlayerIntent Drive(PlayerIntent intent, float dt);   // gets in a vehicle, out of it, or takes it back
		void TieOrRide(const glm::ivec3& post);   // a Zipline Post was used
		void Slide(const PlayerIntent& intent, float dt);     // along a rope
		void Roll(const PlayerIntent& intent, float dt);      // the vehicles, and who sits in one
		void Aim(float dt);                  // the journal
		void Advise(float dt);              // the tips
		void Accompany(float dt);            // the friends: the one it rides, what they shed
		void Listen(float dt);               // blows felt, wind, rain, music

		static std::string SaveShelves(const Realm& realm);
		Inventory& KeptAt(Realm& realm, const glm::ivec3& at);   // in the chest, the trough or the barrel that stands there
		static std::string SaveNotes(const Realm::Written& notes);
		static void LoadNotes(Realm::Written& notes, const std::string& text);
		void FindWay(const glm::ivec3& stone);   // it knows that one from now on
		void Sleep();
		void Bivouac();                                                    // for a night, in a Sleeping Bag
		void Morning();   // if it is night, the next one
		void LoadShelves(Realm& realm, const std::string& text);
		Realm& Here() { return m_Realms[std::size_t(m_Here)]; }
		const Realm& Here() const { return m_Realms[std::size_t(m_Here)]; }
		void StartStreaming();
		bool Arrive();                       // false until the place is there
		float Night() const { return m_Here == 0 ? m_Day.Night() : m_Here == 1 ? 0.35f : 0.5f; }   // always dusk up there, and never day below

		TileSet m_Tiles;
		NearMap m_Around{ m_Tiles };
		float m_SinceAround = 10.0f;         // seconds since the small map was shown
		BlockRegistry m_Blocks;
		ItemRegistry m_Items;
		RecipeBook m_Recipes{ m_Items };
		std::unique_ptr<const Guide> m_Guide;
		std::uint32_t m_Seed = 0;
		int m_Edition = TerraceGenerator::kEdition;   // of the land
		std::array<Realm, 3> m_Realms;
		BlockId m_Gate = kAir;               // which one it comes out of
		float m_Scald = 0.0f;                // seconds before molten glass burns again
		Siege m_Siege;
		int m_RaidNight = -1;                // the last night it was asked whether one comes
		std::optional<glm::ivec3> m_Tying;     // the post a rope starts from, until the other one
		bool m_LeapReady = false;              // the jump key was up since it took a rope
		int m_TyingRealm = 0, m_RopesBack = 0;
		std::optional<glm::ivec3> m_Leaving;   // for that Travel Stone, at the next update
		int m_Here = 0, m_CampRealm = 0;
		bool m_Arriving = false, m_ByGate = false;
		IVoxelRenderer& m_Renderer;
		int m_ViewDistance, m_Threads;
		std::unique_ptr<Population> m_Creatures;
		World m_World;
		Player m_Player;
		std::unique_ptr<Delve> m_Delve;
		DayCycle m_Day;
		float m_Time = 0.0f, m_SinceSave = 0.0f;
		std::unique_ptr<Weather> m_Weather;
		RandomTicks m_Ticks{ 1 };
		SnowCover m_Snow{ 1 };
		bool m_Snowing = false;   // the snow is being laid
		Outline m_Outline;
		bool m_Storm = false;
		Omens m_Omens;
		bool m_Dark = false;
		Omen m_Omen = Omen::None, m_Coming = Omen::None;   // as they were last frame
		int m_Beaten = 0, m_Stars = 0;
		bool m_Gone = false;                 // slept or fainted: the night was not held
		float m_NextStar = 6.0f, m_Swing = 0.0f;
		bool m_Swinging = false;
		HandView m_HandView;
		HandMotion m_Motion;
		ItemModels m_Models;
		Figure m_Figure;
		Look m_Look = Look::Eyes;
		std::optional<Waterfall> m_Fall;            // the nearest one
		float m_Falling = 0.0f, m_SprayWait = 0.0f, m_FallWait = 0.0f;   // m_Falling: how loud it is, 0..1
		Debris m_Debris;
		DangerMarks m_Dangers;
		Burden m_Burden;
		Trash m_Trash;                                                  // not saved: leaving the world empties it
		Practice m_Practice;
		bool m_Bearing = false, m_BearUse = false;                      // the press that lifted or put it down lasts
		float m_SinceHit = 10.0f, m_Chips = 0.0f;
		bool m_HitFell = false, m_UseHeld = false, m_Fought = false;
		std::unique_ptr<Volley> m_Volley;
		Angling m_Angling{ 1 };
		std::uint16_t m_LineTile = 0, m_PlankTile = 0;
		ISounds* m_Sounds = nullptr;
		float m_Hurting = 0.0f, m_NextPhrase = 25.0f, m_NextNote = 0.0f;
		int m_NotesLeft = 0, m_Degree = 0;
		Callings m_Callings;
		Talents m_Talents;
		std::vector<glm::ivec3> m_Vein;      // blocks still to come of a vein, and what they are made of
		BlockId m_VeinOf = kAir;
		int m_VeinLeft = 0;
		std::vector<std::pair<glm::ivec3, BlockId>> m_Cut;   // of a tree, the last ones first
		bool m_One = false;                  // holding Ctrl: only the block aimed at
		glm::vec3 m_Firm{ 0.0f };            // the last firm ground it stood on
		bool m_Digging = false;              // the player is at work: what breaks is its doing
		Errands m_Errands;
		Journal m_Journal;
		float m_NextAim = 2.0f;
		float m_SinceAdvice = 0.0f;
		bool m_Boarding = false;             // the use button is still held since
		VehicleTiles m_VehicleTiles;
		Giver m_Talking;
		glm::ivec3 m_Host{ 0 };              // the sign of the house of who is spoken to
		struct Seen { StorageNetwork What; float When = -1.0f; };
		std::map<std::array<int, 3>, Seen> m_Networks;
		std::optional<glm::ivec3> m_Terminal;   // the last one used: the pocket one opens the same
		int m_TerminalRealm = 0;
		mutable std::vector<Edge> m_Planned;                                   // where a Building Wand would build
		float Blow(const ItemStack& with) const;                        // what a blow with that is worth
		void Drill(const glm::ivec3& at, float harm);                   // a blow on a dummy
		PlayerIntent Bear(PlayerIntent intent);                         // with a chest in the arms, or to take one
		bool Pick(const glm::ivec3& at);                                // a ripe crop there, that grows again
		bool m_Picking = false;                                         // from one to the next while the button is held
		bool m_Collecting = false, m_Using = false, m_Sinks = false;   // m_Using: the use button was held already
		float m_NextSettle = 0.0f;
		Random m_Dice{ 1 };
		std::string m_Notice;
		Tips m_Tips;
		Reminders m_Kept;
		float m_NoticeAge = 1e6f;
		std::string m_Facing;                // the great creature that was there last frame
		std::optional<glm::ivec3> m_Warded;   // the reliquary whose keepers are awake
		bool m_Meeting = false;              // the use button is still held since
		float m_NextShed = 60.0f;
		float m_StrikeWait = 0.0f, m_SinceFainted = 1e6f;
		glm::vec3 m_Camp{ 0.0f };            // where one wakes up: the last hearth opened
		bool m_Parade = false;
		bool m_Started = false;
		std::unique_ptr<WorldStreamer> m_Streamer;   // last: its jobs use all the rest
	};
}
