# Strates

An original block sandbox game made with TNgine: a world of rock terraces, coral dunes and slate-leaved
trees to walk in, dig and build. Everything is in this folder; the engine is used as it is.

## Build and play (Windows)

From this folder:

    cmake --preset windows
    cmake --build --preset windows-release

The game is `build/strates/bin/Release/Strates.exe` (from the root of the repository).

| Keys | |
|---|---|
| Left hand keys (ZQSD / WASD), mouse | walk, look |
| Space, Left Shift, Left Ctrl | jump or rise, run, dive or sink |
| Left / right mouse button | break / place |
| 1 to 8, wheel | what is held |
| E or Tab | bag |
| K, J, M | talents, goals, map |
| F | fly |
| F2, F3 | photo, details |
| F5 | seen from behind, from the front, from the eyes |
| Escape | closes what is open, else pause: options, keys, back to the main menu |

The game opens on its main menu: go on with the last world, choose one, make one (a name, and a seed if one
wishes), the options (view distance, field of view, mouse, sound, full screen...), kept in `options.txt` next to
the executable. A world that is deleted there goes to `Deleted worlds`, it is not lost.

Command line: `--world=Name` (straight into it), `--worlds=Folder`, `--seed=123` (seed of a new world), `--view=5` (view distance, in columns of
32 blocks), `--threads=2` (worker threads), `--tour=20` (flies around and logs the frame times),
`--photo=5` (a photo every 5 seconds), `--novsync`. Worlds are saved in `Mondes`, next to the executable.

## Making things

Things are made as the world is: by laying layers over one another. A few piles are made by hand (in the
bag), the others at the Crafting Table or at the Furnace: use the block to open it. Three
tools, each for one matter: the pickaxe (rock), the axe (wood and leaves), the shovel (loose ground), in
stone, iron, jade or heart stone. They wear out. Veins and deep stone leave nothing without a good enough pickaxe.
Hold Left Ctrl to build against a crafting table or a furnace instead of opening it.

## Staying warm

Nobody starves in Strates: they grow cold. Warmth goes at night, in the frost and in water; it comes back
near a light and with food, and vigour mends while one is warm. Whoever faints wakes up at their camp (the
last furnace opened) without half of their bag. Flying (F) is for building in peace: nothing happens then.

Shalecoats graze by day, dishwalkers measure the marshes and the dunes, driftwicks light the night.
Beside swords: Spears reach far, Daggers are quick and cruel to whoever reels, Mauls are slow and make them reel.
Runes (`Items/Rune`), made from Cave Crystals or found in guarded and dungeon chests, are set at an Upgrade Stone: one in each weapon, tool or shield.
A shield on the belt is raised with the right button, sword in hand: it takes a share of what comes from the front, and all of it when raised just in time, which dazes whoever struck.
Duskrunners hunt in the open at night: they go round, crouch, then leap. Lamps keep them out.
Chillcairns stir in the dark: they take warmth, and keep away from lamps.

## Going further

- Sunken vaults: four broken posts mark a winding stair down to a room with sealed chests.
- Callings: Delver, Keeper and Wanderer rise by digging, fighting and going far.
- Coats, worn with the use button, keep warmth in and blows out.
- Elite creatures: now and then a hostile one is rare, larger, with a power of its own and a better loot (`Creatures/Elite`;
  `--elites` makes all of them so). Elite Cores make Upgrade Salt or the relic one wants.
- Armour: helmet, leggings and boots, in six matters. The three of one matter give one thing more (`ArmourSet` in `Items/Armour`).
- The Deep Bell, made around an Echo Stone from a sealed chest, wakes the Overburden. Its plates turn blows aside
  until it lets itself fall: jump as it lands, then strike while it is open. Its Heart Stone makes the best gear.

## Settling down

- Chests keep things: a click sends a stack to the other side. They cannot be broken while full.
- Crops: Grain (its seeds hide in Tall Grass) wants light, Night Bean (found in sealed chests) wants the dark.
  Sow on bare Dirt; up to three layers of dirt under the plant, each gives one more.
- Red Root, Gourd, Fire Pepper and Frost Berry grow wild, each in its climate: pick one for its seeds. In the Cooking Pot
  they become meals, which feed and then help for minutes; one meal at a time (`Meal` in `Items/Brew`).
- A Travel Stone stands in the middle of each hamlet, and more can be made. Once used, each is known: from any of them one
  goes to any other, for a little warmth. They can be named, and the map shows them.
- The Kiln, a third world far below (`Generation/KilnGenerator`): steps of clay over a sea of molten glass. A Kiln Gate leads
  there. Water sets the glass; cobalt armour or a Fireproof Potion lets one bathe in it. To add a world: a `WorldGenerator`,
  one more `Realm` and its suffix in `GameSession`.
- The Unfired, the great one of the Kiln (`Creatures/Unfired`): blows only count once it has burst, or once frost has cracked it.
- Houses (`Session/Lodgings`): a House Sign in a closed room with a door, a bed and a light brings someone to live there; what stands in the room decides their trade. A Weapon Rack makes it a Guard, who keeps watch before the door. Three houses make a village, which raids come for too.
- Colours: the Paint Brush works on every `Paintable` block (`Blocks/PaintedBlocks.h`): plaster, its stairs and slabs, glass, rugs.
- For a house (`Blocks/HomeBlocks`): trapdoors, beams, wall shelves, potted plants, curtains (use draws them; hold Ctrl to paint them), hanging lamps, and chains one can climb.
- Raids: from the third night on, one night in four, three waves go for the hearth of the hamlet one is in. Keep it alight.
  A Raid Drum calls one at any time (`Session/Siege`, waves at the top of the file).
- Weather: rain, dustfall, rimefall and sporefall, each country its own. Rain makes crops grow faster;
  what falls chills or warms, unless one has a roof.

Also: the map (M) draws itself where one has been; the Sling throws the Coal and other shards of the veins; every
sound is computed at the start (`Game/Sound`), none is a file.

## The Upper Fold

A Portal Stone (crafting table: an Echo Stone and Glow Shards between two beds of Stone Bricks) leads to a second
world: isles on three levels in an endless dusk. Gold is found there, and Skimmers wheel above and dive.
Their vanes make a coat that glides while the jump is held. Whoever falls off lands back in the first
world. Each world is a `Realm`: its generator, its saves, its shelves and its map.

## Water and the hum

Water flows five steps from a spring, falls, and starts again where it lands; without its spring it dries
up. A Clay Jug (furnace, blue clay) carries it. Running over coral sand, it lays blue clay down.

Signals are a hum that goes through stone. Signal Stone, Signal Lamps and Shutters that touch hum together. A
Button (use it) or a Pressure Plate (walk on it) makes them hum; a Signal Inverter hums up and sideways while what
is under it does not. One that hears itself beats like a clock.

A High Bell struck in the Upper Fold calls the Long Fold. Its plates turn blows away, except while it rests
folded, after three sweeps. Its silk makes a coat, and a needle that takes you nine blocks ahead, walls
or not, for a little warmth.

In the code: `Block::OnWake` with `World::Wake` is how a block does something a little later, `FluidBlock`
and `SignalBlocks.h` are built on it.

## Company

Three times what it craves and a creature follows you for good, up to three of them, from one world to the
other: Glow Flowers for a Shalecoat, Grain for a Dishwalker, Sea Grass for a Mossback, Coral Fish for a Broadsail, a
Pearl for a Longcoil if you dare. Those of the sea stay in it and come back when you dive; a Mossback can be ridden there,
and gives air (Ctrl on the bottom to get down). They shed something for you now and then,
and a Dishwalker can be ridden (use it; Ctrl to get down). A Trader passes from time to time by day: use it
to see the six things it trades that day.

A Trough with what a creature craves inside draws those around: they stay near it, eat now and then, put what they shed
in the chests close by, and two of a kind have young. Belts can fill it. In the code: `Session/Herds`.

Friends fight whoever threatens you, and whoever you strike. They learn from it (rank 1 to 10) and bite harder with a
collar. Ctrl and use on one tells it to follow, to wait, or to guard the place; a Whistle calls them all back. The sign
over its head is green, blue or amber. In the code: `Creatures/Bond.h`, `Walker::Attend`, `Population::FoeOf`.

Stones and boards can be laid as thin layers, up to four in a cell; low steps are walked up without jumping.

## Ruins and trinkets

Three kinds of ruins hold a Guarded Chest: broken belfries on the terraces (climb the steps inside), drowned
wells (dive down the shaft, the hall is at the bottom) and shrines on the isles of the Upper Fold. Touch the
chest and those who keep it wake; once they are down the ward gives way and it can be broken open. Go away
and they sleep again. A Coursewarden is a wall from the front: step aside when it raises its hands, and strike
its back. A Creaser folds away when struck and opens behind you.

A guarded chest always holds a trinket. Use one to wear it, three at a time; click it in the bag to take it off, and
point at it to read what it does: jump again in the air, climb walls, dart, reach further, dig faster...

## Lines, potions and the Undersong

A Fishing Line is thrown with the use button; when the float goes under, use it again. What bites depends on the
place: warm or cold country, night, the Upper Fold, or water below the ground, where the Cave Fish are.

A Brewing Pot turns bottles, a catch and something from the land into potions. Each works for a while; the time
left is shown in the corner.

The Blind Bell is only answered far below the ground. The Undersong cannot be harmed while its three voices
sing: silence them and it falls for a few seconds. Jump over the waves it sends along the floor. Its Hollow
Voices make a horn that strikes all around, and a coat.

## Hamlets, errands and upgrades

The Tierfolk live in hamlets: a furnace, an Upgrade Stone and up to six houses in tiers. The map shows the
nearest one in amber. Talk to them with the use button: they ask for things, for creatures to be brought down,
for a guarded chest to be opened or for a parcel to be carried to another hamlet. Three errands at a time; the more
are done, the more they ask and give.

Their thanks always hold Upgrade Salt. At an Upgrade Stone, salt and Iron Plates upgrade the tool or sling in
hand, up to five times: stronger, longer lived, and mended.

## Machines

Machines run by themselves, and a signal that touches one stops it.

- A Conveyor goes the way you looked when you put it down. It carries things, creatures and you, climbs or goes
  down one block at a time, and puts things in the chest at its end. The use button takes what is on it.
- An Item Puller takes things out of the chest behind it, for the conveyor or the chest ahead.
- A Sorting Conveyor hands things to the chests beside it that already hold some of the same.
- A Lift raises whoever stands above it, up to 32 blocks; hold Left Ctrl to go down, step off at any floor.

In the code: `Session/Freight` does the work for the blocks of `Blocks/MachineBlocks.h`, one for each world.

## Storage

- A Crafting Table, a Furnace or a Brewing Pot also uses what is in the chests within 8 blocks of it.
- Later on, a storage network: a Storage Core, a Storage Terminal, and Storage Cables touching the chests. The terminal
  shows all that the chests hold: click for a stack, right click for one, type to search. Its Craft tab makes things
  out of them with the work stations the cables touch.
- A conveyor that ends at the core puts things in the network.
- A Pocket Terminal opens the last Storage Terminal used from afar, as long as that place is loaded.

In the code: `Session/StorageNetwork` finds the chests, for the blocks of `Blocks/NetworkBlocks.h` and for work stations.

## Building and far countries

- Stairs, fences, gates, brick walls, glass panes, doors and ladders, all made at a Crafting Table. Stairs put under a
  ceiling hang from it. Doors and gates open by hand or by a signal.
- A bed skips the night, and is where one wakes up after fainting. Tables, chairs, bookshelves and candles furnish; a
  sign shows its text to whoever looks at it (use it to write).
- Plaster and glass in eight colours, dyed with what is found around.
- Four more countries: the Cinder Barrens, the Shiver Fields, the Parasol Wood and the Salt Pans. In worlds made before
  they existed, they only start some 900 blocks away from the origin, so that nothing changes where people live.

In the code: a block of `Blocks/ShapedBlocks.h` lists its boxes once (`Boxes`), for drawing, collisions, aiming and its
picture in the bag. `TerraceGenerator::kEdition` counts the changes of the land; a save keeps its own (`terres`).

## Life in the far countries

- Kilnbacks graze in the Cinder Barrens (a Cinder Bloom wins them over, and they can be ridden), Sleetlings slide at
  whoever crosses the Shiver Fields (a step aside, and a wall stuns them), Puffdrifts warm whoever stands under them in
  the Parasol Wood, and Saltlings pass for crystals in the Salt Pans.
- What they leave makes a Fur Coat, Salted Fish, Spore Soup and the Ember Bell, that wakes the Quenchless. Its shell only
  cracks in its own fire: bring it onto a mark, and leave in time. Its Ember Cores make the best tools, sling and coat.
- A Harvester cuts the ripe crops around it, sows them again and hands the crop to the chest or conveyor beside it. A
  Crafter makes what it was shown (use it with that in hand), from the chest behind it to what is ahead; some things
  need a Furnace or a Brewing Pot beside it. A signal stops both.

In the code: `Creatures/FarBestiary.cpp`; `Session/Freight` runs the machines. `--parade` shows who lives where one stands.

## Getting around, and things to aim for

- A Boat goes on water (and slides far on ice), a Cart on Rails: use it to get in, Ctrl to get out, strike it to take it
  back. Rails join by themselves, round bends and one step up or down; Power Rails push, and a signal holds the carts.
- J opens the goals: a good forty of them in five chapters, in any order, each with a small reward.
- Great ruins stand in the land: Old Quarries, Old Keeps and Viaducts whose rails still work. The map shows in violet
  those one has seen. Worlds made before them only have some more than 900 blocks from the start.

In the code: `Vehicles/` (derive from `Vehicle`), `Blocks/RailBlock`, `Progress/Journal` (a table of goals), `Generation/Landmarks`
(derive from `Landmark`).

## Talents, and striking from afar

- At ranks 3, 7 and 12, each calling lets one choose a talent out of two (K). Taking the other one later costs an
  Upgrade Salt.
- A bow is drawn while the use button is held and shoots when it is let go: the further drawn, the harder. Arrows that
  end in a wall can be picked up again. Fire Arrows go on burning, Frost Arrows slow, Blast Arrows burst.
- Staffs need no arrows: they take the warmth of who holds them. A Blast Flask also digs soft rock.

In the code: `Progress/Talents` (a table; what a talent does is a `Boons`), `Items/Archery`, `Items/Shot` (what a shot
does where it lands), `Creatures/Volley`.

## Nights that are not like the others

- From the third day on, one night in five is a Restless Night: the sky turns red and night creatures come in numbers.
  Beat five of them and stay up until the morning (no sleeping, no fainting) for a reward.
- One night in five, stars fall. Dig them up where they land: Star Dust makes Star Arrows, Star Lamps and the Star Charm.
- Flintspitters (dark places), Cinderjacks (Cinder Barrens) and Rimewisps (Shiver Fields) strike from afar. Keep moving,
  put a wall between, or strike at the right time: what they throw goes back where one looks.

- The Star Bell, made of Star Dust, calls The Waning Crown. Its rings turn blows aside: strike its golden lights back
  at it until it falls (`Creatures/WaningCrown`).

In the code: `Session/Omens` (which night is which: the seed and the date, nothing saved), `Creatures/Casters` (derive
from `Caster` for another one), `Volley::Return`.

## Getting around

- Grappling Hooks: aim at a wall and hold the use button to be pulled there; the jump lets go with a leap.
- The Silk Wing: hold the jump in the air to fly. Dive to go faster, look up to climb with that speed.
- An Air Vent lifts who stands over it (Ctrl to go down); hot rock lifts wings. A Bounce Pad throws back up who falls on it.

In the code: `Player::Hang`, `Player::Wing`, `Player::Draft`; `Items/Grapple`; `DraftBlock` and `SpringBlock`; what one sees
of it is in `Session/Rigging`.

## Dungeons

A stair under four posts leads down to twenty-five rooms: spikes that come out a moment after one steps on them, Monster Nests
that send more until they are broken, and a Key Chest. Its key opens the Locked Door of the furthest room, where the Dungeon
Chest is. Swords strike harder than tools, and also those beside the one aimed at. In the code: `Generation/Dungeons`,
`Blocks/DungeonBlocks`, `Session/Delve`, `Blade` in `Items/Tool`.

## Under the ground

Great rooms lie deep down, some full of Glowcaps, some of crystals, with a pool in the middle. Gloamwings fly there, a Gemback
grows crystals (it likes Glowcaps), and a Dripfang hangs from the ceiling: look up. Worlds made before have them away from
the start. In the code: `Generation/Hollows`, `Creatures/HollowBestiary`.

- The Crystal Bell calls The Old Geode, which rolls straight at whoever rang. Shut, blows do nearly nothing: step aside with
  a wall behind, it splits open against it (`Creatures/OldGeode`).
- Its cores make the Geode Hammer, which digs nine blocks at a time (`Item::Wide`), and the Geode Shell.

## Under the sea

- Kelp, sea grass, corals and Lamp Weed grow on the sea bed. Pearl Shells hold pearls, and wrecks a sealed chest. Worlds made
  before have them away from the start.
- Glints and Ribbonfins go in schools, a Mossback carries a garden and shuts itself in when struck, a Sidler walks
  sideways and pinches back, a Longcoil circles whoever swims there before it darts.
- Broadsails glide, Bellmotes light the water and sting. A Snagjaw looks like a stone: when its
  mouth opens, get out of the way.
- Flippers swim faster, a Diving Mask sees far and saves breath, a Kelp Roll gives some back.

In the code: `Blocks/WetBlocks` (what stands in the water), `Generation/SeaBed`, `Creatures/Swimmer.h` (derive from it for another one), `SeaBestiary`, `ReefBestiary`.

## What one feels

- A blow pushes one away from where it came, tips the view and lights that side of the screen. Blows that land shake off
  bits and mark the sight; digging throws chips.
- The hand shows what it holds, and swings with it. Nothing is drawn for that: `Session/HandView` cuts the item's picture.
- A wing has its own place in the bag. Leaf Wing, Silk Wing, Crown Wing: each flies better than the one before.

In the code: `Vitals::Blow` (hurts and pushes; `Hurt` only hurts), `Player::Shove`, `Player::Shake`, `Session/Debris`,
`GameSession::Feel`, `Items/Wing`.

Measuring: `--tour=N` flies by itself, `--measure=N` counts while someone plays, `--storm` forces the weather, `--omen=1|2` the kind of night, `--silent` mutes.
`StratesTests --find=cache --seed=42` tells where blocks are.
`StratesTests --part=1/3` runs a third of the tests; `StratesTests --workshop=<folder of the worlds>` makes a world called
Workshop with machines at work (`Strates --world=Workshop`).

In the code and the saves, blocks and items go by French keys (`presse` is the Crafting Table): names shown on
screen can change without touching a save.

## Layers

- `Game/`: the rules, in plain C++ without the engine. Blocks, world, light, terrain, meshes, items,
  creatures, player, session. Tested alone by `Tests/`.
- `App/`: the executable. Opens the window with TNgine and lends the game a renderer (`IVoxelRenderer`)
  and a mouse (`IGamePlatform`).
- `Scripts/`: the engine's scripts, which drive a `GameSession`: `WorldScript`, `PlayerScript`, `HudScript`,
  `MenuScript`; `Ui/` holds the pieces every screen is made of (`Look.h`).
- `Assets/`: the scene and the shaders. Block textures are painted by code (`Game/Render/TilePainter`).

## To add something

- A block: one line in `Game/Blocks/GameBlocks.cpp`, a painter in `TilePainter.cpp`. New behaviour: a
  class derived from `Block`.
- An item: one line in `Game/Items/GameItems.cpp`; new behaviour: a class derived from `Item` (or `Tool`).
- A recipe: one line in the same file, the pile from the bottom to the top.
- Something that grows or stands on the ground: a class derived from `Feature`.
- A creature: a class derived from `Creature` or `Walker` and its entry in `Game/Creatures/Bestiary.cpp`.
- Another world: a class derived from `WorldGenerator`.
