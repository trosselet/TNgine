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

Options: `--monde=Name`, `--graine=123` (seed of a new world), `--vue=5` (view distance, in columns of
32 blocks), `--fils=2` (worker threads), `--tour=20` (flies around and logs the frame times),
`--photo=5` (a photo every 5 seconds), `--novsync`. Worlds are saved in `Mondes`, next to the executable.

## Making things

Things are made as the world is: by laying layers over one another. A few piles are made by hand (in the
bag), the others at the layer press (`presse`) or at the hearth (`foyer`): use the block to open it. Three
tools, each for one matter: the burin (rock), the serpe (wood and leaves), the racloir (loose ground), in
ocrelle, ferrane or verdine. They wear out. Veins and night rock leave nothing without a good enough burin.
Hold Left Ctrl to build against a press or a hearth instead of opening it.

## Layers

- `Game/`: the rules, in plain C++ without the engine. Blocks, world, light, terrain, meshes, items,
  player, session. Tested alone by `Tests/`.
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
- Another world: a class derived from `WorldGenerator`.
