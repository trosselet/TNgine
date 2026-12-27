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
| F | fly |
| F2, F3 | photo, details |
| Escape | let the mouse go (click to take it back) |

Options: `--world=Name`, `--seed=123` (seed of a new world), `--view=5` (view distance, in columns of
32 blocks), `--threads=2` (worker threads), `--tour=20` (flies around and logs the frame times),
`--photo=5` (a photo every 5 seconds), `--novsync`. Worlds are saved in `Mondes`, next to the executable.

## Making things

Things are made as the world is: by laying layers over one another. A few piles are made by hand (in the
bag), the others at the Layer Press or at the Hearth: use the block to open it. Three
tools, each for one matter: the chisel (rock), the billhook (wood and leaves), the rake (loose ground), in
ochrite, ferrane or verdine. They wear out. Veins and night rock leave nothing without a good enough chisel.
Hold Left Ctrl to build against a press or a hearth instead of opening it.

## Staying warm

Nobody starves in Strates: they grow cold. Warmth goes at night, in the frost and in water; it comes back
near a light and with food, and vigour mends while one is warm. Whoever faints wakes up at their camp (the
last hearth opened) without half of their bag. Flying (F) is for building in peace: nothing happens then.

Shalecoats graze by day, dishwalkers measure the marshes and the dunes, driftwicks light the night.
Chillcairns stir in the dark: they take warmth, and keep away from lamps.

## Going further

- Sunken vaults: four broken posts mark a winding stair down to a room with sealed caches.
- Callings: Delver, Keeper and Wanderer rise by digging, fighting and going far.
- Mantles, worn with the use button, keep warmth in and blows out.
- The Deep Bell, made around an Echo Stone from a cache, wakes the Overburden. Its plates turn blows aside
  until it lets itself fall: jump as it lands, then strike while it is open. Its Heartbed makes the best gear.

## Settling down

- Shelf Stacks keep things: a click sends a stack to the other side. They cannot be broken while full.
- Crops: Thermel (its seeds hide in Frizzgrass) wants light, Duskpod (found in sealed caches) wants the dark.
  Sow on bare Plum Loam; up to three layers of loam under the plant, each gives one more.
- Weather: rain, dustfall, rimefall and sporefall, each country its own. Rain makes crops grow faster;
  what falls chills or warms, unless one has a roof.

Also: the map (M) draws itself where one has been; the Shard Sling throws the shards of the veins; every
sound is computed at the start (`Game/Sound`), none is a file.

## The Upper Fold

A Fold Stone (layer press: an Echo Stone and Luminel between two beds of Coursed Shale) leads to a second
world: isles on three levels in an endless dusk. Aurine is found there, and Skimmers wheel above and dive.
Their vanes make a mantle that glides while the jump is held. Whoever falls off lands back in the first
world. Each world is a `Realm`: its generator, its saves, its shelves and its map.

## Water and the hum

Water flows five steps from a spring, falls, and starts again where it lands; without its spring it dries
up. A Marl Jug (hearth, blue marl) carries it. Running over coral dust, it lays blue marl down.

Signals are a hum that goes through stone. Humshale, Hum Lamps and Shutters that touch hum together. A
Knocker (use it) or a Tread Slate (walk on it) makes them hum; a Hush Stone hums up and sideways while what
is under it does not. One that hears itself beats like a clock.

A High Bell struck in the Upper Fold calls the Long Fold. Its plates turn blows away, except while it rests
folded, after three sweeps. Its silk makes a mantle, and a needle that takes you nine blocks ahead, walls
or not, for a little warmth.

In the code: `Block::OnWake` with `World::Wake` is how a block does something a little later, `FluidBlock`
and `SignalBlocks.h` are built on it.

## Company

Three times what it craves and a creature follows you for good, up to three of them, from one world to the
other: Glowbells for a Shalecoat, Thermel Ears for a Dishwalker. They shed something for you now and then,
and a Dishwalker can be ridden (use it; Ctrl to get down). A Pedlar passes from time to time by day: use it
to see the six things it trades that day.

Stones and boards can be laid as thin layers, up to four in a cell; low steps are walked up without jumping.

## Ruins and trinkets

Three kinds of ruins hold a Warded Reliquary: broken belfries on the terraces (climb the steps inside), drowned
wells (dive down the shaft, the hall is at the bottom) and shrines on the isles of the Upper Fold. Touch the
reliquary and those who keep it wake; once they are down the ward gives way and it can be broken open. Go away
and they sleep again. A Coursewarden is a wall from the front: step aside when it raises its hands, and strike
its back. A Creaser folds away when struck and opens behind you.

A reliquary always holds a trinket. Use one to wear it, three at a time; click it in the bag to take it off, and
point at it to read what it does: jump again in the air, climb walls, dart, reach further, dig faster...

## Lines, brews and the Undersong

A Drift Line is thrown with the use button; when the float goes under, use it again. What bites depends on the
place: warm or cold country, night, the Upper Fold, or water below the ground, where the Blindfins are.

A Steeping Urn turns flasks, a catch and something from the land into brews. Each works for a while; the time
left is shown in the corner.

The Blind Bell is only answered far below the ground. The Undersong cannot be harmed while its three voices
sing: silence them and it falls for a few seconds. Jump over the waves it sends along the floor. Its Hollow
Voices make a horn that strikes all around, and a mantle.

Measuring: `--tour=N` flies by itself, `--measure=N` counts while someone plays, `--storm` forces the weather, `--silent` mutes.
`StratesTests --find=cache --seed=42` tells where blocks are.

## Layers

- `Game/`: the rules, in plain C++ without the engine. Blocks, world, light, terrain, meshes, items,
  creatures, player, session. Tested alone by `Tests/`.
- `App/`: the executable. Opens the window with TNgine and lends the game a renderer (`IVoxelRenderer`)
  and a mouse (`IGamePlatform`).
- `Scripts/`: the engine's scripts, which drive a `GameSession`: `WorldScript`, `PlayerScript`, `HudScript`.
- `Assets/`: the scene and the shaders. Block textures are painted by code (`Game/Render/TilePainter`).

## To add something

- A block: one line in `Game/Blocks/GameBlocks.cpp`, a painter in `TilePainter.cpp`. New behaviour: a
  class derived from `Block`.
- An item: one line in `Game/Items/GameItems.cpp`; new behaviour: a class derived from `Item` (or `Tool`).
- A recipe: one line in the same file, the pile from the bottom to the top.
- Something that grows or stands on the ground: a class derived from `Feature`.
- A creature: a class derived from `Creature` or `Walker` and its entry in `Game/Creatures/Bestiary.cpp`.
- Another world: a class derived from `WorldGenerator`.
