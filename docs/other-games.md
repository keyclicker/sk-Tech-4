# The engine for other games

What it took to make Dapple on an engine that was made for Doom 3: a calm puzzle
game with a mouse, a fixed camera and no player. In it one turns the sun around
a floating garden until everybody has the light that they like, and the shadows
of the engine are the puzzle. The game lives in a repo of its own. Facts and
pain, input for the plan of stage 4. Not a design.

In short: the renderer, the sound, the files and the tools serve another game
well. What stands between them, `idSession`, `idGame` and the player's input, is
Doom 3 up to the names of its files. And all that makes a world move is in
Doom's game module, so another game starts either with all of Doom or with
nothing.

## The way that was taken

A module of its own, `dapple.so`: 3500 lines of C++, of which some 200 only
answer questions that a Doom would be asked. It has no entity system, no
scripts, no physics and no saved games.

A mod, with defs and scripts on the game module of Doom 3, was ruled out by
reading the code, not by trying: there is no level without an `idPlayer`, and he
brings a body, a view from his eyes, a weapon, a PDA and a HUD. A script can
hide them one by one, but can't ask for the place of the mouse.

## What fought back

Worst first.

1. **There is nothing between "all of Doom" and "nothing".** Entities, spawning,
   the clip world, physics, animation, events, scripts and what is visible to
   whom are in `game/`, together with monsters and weapons, not in a library.
   Dapple wrote the little it needs again, and could, as it is a board with nine
   things on it. A game with bodies that fall would have had to copy
   `game/physics`.
2. **Input is a player who walks.** `usercmd_t` (`framework/UsercmdGen.h`) has
   view angles, three axes to move, an attack button and an impulse. There was
   no way to learn where the mouse is, as the system's cursor is always caught.
   Fixed for Dapple: `idGame::HasCursor()` and `idSys::GetMousePosition()`. Not
   solved: one position, nothing for several fingers, and a click has to be
   bound to `_attack`.
3. **`idGame` is the interface of a multiplayer shooter** (`game/Game.h`). 40
   pure virtual methods, about half of them for snapshots, servers and clients.
   All have to be there, `SoloGame.h` is nothing else. `gameReturn_t`, what a
   frame gives back, is health, heart rate, stamina and combat.
4. **The session is Doom's** (`framework/Session.cpp`, `Session_menu.cpp`).
   - A program always starts in `guis/mainmenu.gui`, and nothing but a menu or
     the command line can start the first level. Dapple has a menu that is empty
     and says "begin" at once. The command has to come from `onTime 0`: from
     `onActivate` it is lost.
   - The game doesn't run while any GUI is open.
   - Each new map saves the game. That asks the player's `health` first, so a
     game without one prints "You must be alive to save the game" for every
     level. A game that answers has to have saves.
   - `startGame` without a map is `game/mars_city1`, a nightmare mode and CD
     keys of Doom 3 are built in, the files `doomkey` and `xpkey` (`Licensee.h`)
     too.
5. **The first start overrides the game's settings.** `default.cfg` is read,
   then the engine guesses the machine and sets antialiasing, texture filtering
   and speakers by Doom's own table (`SetMachineSpec`, `Com_ExecMachineSpec_f`
   in `Common.cpp`). Antialiasing was off for everybody who opened the page, and
   nothing said why. Dapple sets them again from a second file, `start.cfg`.
6. **Shaders are data of Doom, and the default ones aren't here.** The engine
   can't draw a lit surface without `glprogs/interaction.vfp` and `shadow.vp`,
   and those come with the game that one buys. The ones of `tests/data` are a
   start, with a trap: a vertex program without `OPTION ARB_position_invariant`
   flickers on OpenGL and is fine on WebGPU.
7. **Light is for dark rooms.** A light has an end and no sky, there is no
   ambient light besides a second stage by hand, and shadows are black with hard
   edges. A bright look means colours of one's own: Dapple has a palette for the
   light of the sun and another one for that of the sky, which is drawn
   everywhere. No colour per vertex in md5, no soft shadows, no tone mapping.
   For this game the hard edges are right, they are the puzzle.
8. **WebGPU had no antialiasing.** Doom's textures hide it, plain colours don't.
   Fixed: `r_multiSamples` works on both backends.
9. **2D is a screen of 640 x 480** (`renderer/RenderSystem.h`,
   `ui/DeviceContext.h`), stretched over the window. A circle is an egg until
   the game corrects it itself, and nothing helps with a tall window. The
   letters are bitmaps of three sizes.
10. **A level has to be a building.** `map` wants a `.proc` and a `.cm`, `dmap`
    wants brushes that are closed around everything. Each garden is in a box
    that nobody sees. The compilers ask for a material `_tracemodel` and a def
    `aas_types` that no monster will ever use.
11. **The tools know two games.** `editGames` in `edit/EditProject.cpp` is
    `base` and `d3xp`, and `--data` needs a folder `base`, if only an empty one.
    The editor, the compilers and the GUIs use `idGameEdit`, another 56 pure
    virtual methods. `game.input` of `sk4` refuses to work without a player
    (`framework/RemoteControl.cpp`), so Dapple's robot moves the mouse with a
    console command. The editor shows only `idLight` as light, and what the game
    does to a colour at run time is missing there: the gardens look too bright.
12. **A clean start prints 25 different warnings** about files of Doom that
    nobody misses: `guis/restart.gui`, `guis/takeNotes.gui`, `ui/assets/*`,
    `splashscreen`, ids of its strings, `fonts/english`. A real problem hides
    well between them.
13. **Smaller ones.** `idlib/precompiled.h` includes `game/Game_local.h` of
    Doom, another module has to go around it. The renderer asks the game for the
    time (`GetTimeGroupTime` in `tr_light.cpp`, for the slow motion of the
    expansion). The web links one game into the engine, so each game is a build
    of its own. The axes of a render entity can't be scaled, small things grow
    by their joints. A `.cm` that is there stays as it was after some changes of
    a map, see [known-bugs.md](known-bugs.md).

## A game outside of this repo

It needs nothing from the engine that isn't there. The game's own
`CMakeLists.txt` takes a checkout of the engine in as a part of its build, and
adds its module with the function that `game/` uses:

```cmake
# the web links one game in, Linux loads it
if( EMSCRIPTEN )
	set( SKTECH4_STATIC_GAME mygame CACHE STRING "" )
endif()
set( BUILD_TESTING OFF CACHE BOOL "" )

add_subdirectory( ${ENGINE} engine EXCLUDE_FROM_ALL )
if( EMSCRIPTEN )
	include( ${ENGINE}/cmake/web.cmake )
endif()
set( CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR} )

sktech4_add_game( mygame Module.cpp ... )
target_include_directories( mygame PRIVATE ${ENGINE} )
```

The targets are `mygame`, `sktech4`, and for tools and tests `sk4` with
`sktech4-headless`. `idGame` is no stable interface: such a game should name the
commit of the engine that it is made for.

## What was easy

- **A module is a file.** `fs_game dapple` finds and loads it, the web build
  links it in with one option.
- **The render world is a clean interface.** Models, lights and a view are three
  structs and three calls, and need nothing of the game. Any camera works, from
  above and narrow too.
- **Joints from code.** All models are `md5mesh`, and the game sets the joints
  itself: petals open, a sheep hops, a leaf grows, and the shadow is right
  without a word.
- **Shadows as a rule of a game.** They are sharp and exact to the pixel, and
  the same everywhere. The rules of Dapple use simple shapes of their own, close
  enough to what is drawn.
- **Materials.** Parameters from the game reach every stage, so the time of the
  day is three numbers.
- **All assets are text or simple files.** Scripts make models, maps, letters
  and sounds, and `sk4` compiles them.
- **`sk4 batch`.** A robot plays the whole game with a mouse, in 1.5 s, without
  a window or a GPU. That is the test of the game.
- **The editor opened the project** as it is, with the game's own entities and
  their help, and found no problems. Building a level in it wasn't tried.
- **The page.** The engine with a game and all data is 5 MB, and settings
  survive a visit.

## What Dapple doesn't tell

It has no physics, no characters that find their way, no saves, no levels that
are large, no split screen and no network. How well the engine serves games with
those is still open. Touch was not tried, neither were other browsers than
Chromium.
