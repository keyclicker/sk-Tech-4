# Decisions

Newest last. Each entry: the choice, the reason, what it beat.

## 1. Modules move to the repository root under their old names

`neo/renderer` becomes `renderer`, and so on. Anyone who knows Doom 3
finds their way, and relative includes keep working.
Passed over: a new `src/`/`engine/` layout, which is nesting again.

## 2. The MFC editors go, the map compilers stay

Radiant and its siblings are Windows-only MFC and can't be ported. Stage
3 writes a new editor, after a study of these (plan 3.0). `dmap`,
`runaas`, `roq` and `renderbump` are portable and stay. The originals
remain in the first commit.

## 3. OpenGL stays as a second backend

The user asked for it, for compatibility. It is also the reference the
WebGPU backend is compared with. Only the ARB2 path stays: NV10, NV20,
R200 and Cg serve hardware nobody has.

## 4. A native Linux build comes before the web one

It gives a debugger, sanitizers and a picture known to be right.
Porting to the web and to WebGPU blind, at once, would not.

## 5. The backend seam is the render command list

The front end already hands the back end a list of commands
(`RC_DRAW_VIEW`, `RC_SWAP_BUFFERS`, ...). A backend consumes that list
and owns images and vertex buffers. Future Vulkan or Metal backends
plug in at the same place.
Passed over: a generic RHI below the back end. It suits stage 5, when
the renderer itself changes.

## 6. One `webgpu.h` backend for web and native

Emscripten uses Dawn's `emdawnwebgpu` port, native uses `wgpu-native`.

## 7. SDL3 is the platform layer

Window, input, audio device and GL context, native and web, from one
code base in `sys/sdl`. It replaces the X11, Win32 and Cocoa layers.

## 8. Sound uses the engine's own mixer

id's software mixer feeds an SDL3 audio stream. OpenAL and EAX go: one
path sounds the same everywhere and has no dependency.
Lost: EFX reverb, which the software path never had.

## 9. The web build is single-threaded

No `SharedArrayBuffer`, so the page needs no COOP/COEP headers and can
be hosted anywhere. The async tic runs from the main loop.

## 10. Small codecs are vendored, SDL3 and wgpu are fetched

`stb_vorbis`, `stb_image` and `miniz` replace the bundled Ogg Vorbis,
jpeg-6 and unzip code: single files, permissive licences, the same in
every target. Bigger dependencies come through CMake `FetchContent`,
pinned by hash.

## 11. The Doom 3 demo is the test content

It is free to download, so any contributor can reproduce a run. It is
not redistributable, so CI only runs tests that need no game data.

## 12. 64-bit only, on top of dhewm3's fixes

`dhewm3` fixed the same source for 64-bit over ten years, and it is
GPLv3 too. Its fixes are ported, not its features or its behaviour
changes. Each file that has some says so under id's header. Script
objects, event arguments and saved games hold pointers at their full
size, so saved games of the 2004 binaries don't load.
Passed over: starting from `dhewm3` itself, whose history and choices
are its own.

## 13. Strict aliasing stays off until stage 2

`-fno-strict-aliasing`: floats are read as ints and structs cast into
each other in every module. Math is strict instead: no `-ffast-math`,
no contraction into fused multiply-adds, so every CPU computes the same.

## 14. A null platform, not a null renderer

`sys/null` implements the platform layer without devices: OpenGL
functions that do nothing, an audio device nobody hears, no input. The
renderer and the mixer above it are the real ones and run headless.
Passed over: `if` checks for a missing renderer in every caller.

## 15. Game code comes from the engine's directory

`base.so` and `d3xp.so` are looked for next to the executable, never
in a pk4: id's own ones are 32-bit, and native code from a server is a
security hole. A pure server still checks the pk4 files, with the same
checksums as the original. The protocol minor version is 42, so the
original 1.3.1 clients are refused instead of desynchronized.
The CD key check is off, as id's authorization server is gone.

## 16. The demo is recognized at run time

`base/` without a pk4 next to `demo/` with one selects `fs_game demo`.
One binary runs the demo and the full game.
Passed over: id's `ID_DEMO_BUILD`, a separate build with features cut.

## 17. The desktop's resolution by default

`r_mode -2`, the new default, takes the size of the desktop, and
`r_aspectRatio -1` the shape of the window. id picked one of nine 4:3
modes by the amount of video memory. Those modes still work: fullscreen
switches the display to one if it has it, else it stays as it is.
A window can be resized at any time.

## 18. Regression runs replace the clock, not the engine

With `com_fixedStep 1` the main loop runs one tic per frame and no thread
does. The game, the sound mixer and the front end are the real ones, at
the speed the machine can do, and two runs give the same pixels.
Passed over: `com_fixedTic`, which leaves GUIs, sound and the random seed
on the wall clock.

## 19. Events call their handlers through typed thunks

`EVENT()` makes a small function per handler that unpacks an event's
arguments into the types the handler really has. id cast every handler
to `void ()` and back to a guess made from the event's format, which
WebAssembly traps on and 64-bit calls get wrong in silence. Starting the
game now fails if a handler and its event disagree.
Passed over: keeping the generated switch of 510 casts and fixing
handlers as they trap.

## 20. Code asks `SYS_CAN_WAIT` before it waits

The page's thread belongs to the browser. A constant, false on the web,
guards each of the few places that wait, and the web's `Sys_Sleep` and
`Sys_WaitForEvent` report whatever was missed. No Asyncify.
Passed over: `#ifdef __EMSCRIPTEN__` in the framework.

## 21. The page owns the mouse and the files

SDL3 drives the canvas as it drives a window, through the same `sys/sdl`.
What only a browser can grant stays with the page: it offers to take the
mouse, and turns a lost mouse into Escape, as the browser swallows that
key. It hands packs from OPFS over in memory.
Passed over: input and sound of our own, a second time; an engine in a
Worker, as input, sound and SDL would need a proxy.

## 22. WebGPU has to match OpenGL, not improve on it

The two backends draw the same picture, 99.8% of the pixels within one
level, so OpenGL can judge every change to WebGPU. Where id's OpenGL code
has quirks, WebGPU copies them: the order of the rows, or which pixel an
edge of a GUI belongs to. OpenGL stays the default natively.
Passed over: a renderer of its own design, which nothing could check.

## 23. Tests pin what the code does, bit for bit where it can be

The tests of `idlib` expect today's results, bugs included where a save,
a demo, the network or a map may depend on them. IEEE arithmetic and
square roots give the same bits in GCC release, Clang sanitizer and
wasm32 builds, so those are a checksum. What goes through `sin` or `pow` belongs
to the C library and is compared with a tolerance.
Passed over: tolerances everywhere, which let the simulation drift.

## 24. Golden tests run the real engine on content of our own

`sktech4-golden` links the objects of the headless engine, starts it on
`tests/data` and compares what it makes as text. Nothing is mocked, and CI
needs no game data. GCC release and Clang sanitizer builds agree on every
bit, simulation included, so there are no tolerances.
The web build compares with the same files in Node, 32 bits against 64.
Passed over: hashes, which say that something changed but not what; a
second set of files for the web; tolerances, as a last bit that differs
moves a box by half a room.

## 25. One game tree, built twice

`d3xp/` is a copy of `game/` with the expansion inside `_D3XP` blocks.
Leave those out and 1400 lines of 130000 differ. So there is one `game/`,
compiled into `base` and, with `_D3XP`, into `d3xp`. It comes before the
modernization, which would otherwise be done twice and drift apart.
`_D3XP` is the only switch, id's `CTF` was always on with it. Where the two
differ in what a player, a save or a mod can see, both ways stay, even if
one is a fix. Only checks for null pointers went over to the other side.
`SlowTime()`, `FastTime()` and `GetTimeGroup()` are there in both, so that
code does not ask which game it is in: the base game has one clock.
Passed over: dropping `d3xp`, which existing content needs; giving the base
game the fixes of the expansion, as that changes the simulation.

## 26. Stage 2 changes the code, not the results

Format first, then what `clang-tidy` can do alone, then by hand. The
first two are proven by equal object code or golden files, so that nobody
has to read a diff of the whole tree. A fix that changes results gets its
own pull request.

## 27. clang-format decides how the code looks

id's look, at 80 columns: tabs, `foo( bar )`, names of members in a column.
What the tool can't do is gone: parameters and table cells in columns, long
comments at the end of a line, which moved above it. A comma after the last
row gives every row of a table its own line. `// clang-format off` is for
the few tables that lose their meaning otherwise. The version is fixed, as
every release breaks lines at other places.
Passed over: lining up the arguments under the opening bracket, which makes
deep code unreadable at 80 columns.

## 28. clang-tidy enforces what is not a matter of taste

`.clang-tidy` lists the checks, all of them errors, and the whole tree
passes. A check is in if its findings are mistakes, or if its fix can be
done by the tool and changes nothing. CI remembers what passed, by the
preprocessed text, and looks only at what changed.
Code that no build compiles is gone, with every switch that has one value.
Headers say `#pragma once`.
Passed over: automatic range-`for` and `auto`, as the tool's names say less
than the index did; simplified conditions, as `!( a < b )` is not `a >= b`
for a NaN; checks against magic numbers, pointer arithmetic and unions, as
an engine is made of those; only the changed files in CI, as a header
breaks files that did not change.

## 30. The game's part of a save has a header and an end

The save says which format, build, game module and pointer size it is of,
and ends with a mark. If one is wrong the game says so and starts the level
over, as the original does for other scripts, before it has touched
anything. Saves from before the header still load, unless they have an
entity of a class that has saved more since. Newer changes that break old
saves raise `SAVE_FORMAT_VERSION` in `game/gamesys/SaveGame.cpp`.
Passed over: raising the session's `SAVEGAME_VERSION`, which would refuse
every older save; a format without pointer sizes, as script variables are
saved as raw memory.

## 31. An event's declaration is checked by the compiler, its handler isn't

The types in an `idEventDef` are what `PostEventMS` and `ProcessEvent` take,
a mismatch does not compile. A class's `EVENT( ... )` line sees only an
`extern` of the declaration, so that the handler fits is checked at
startup, for all of them at once. Moving the 500 declarations to the headers
would buy little for a change in every class.

## 32. No GitHub CI

The user turned it off. The same checks run locally, before a pull
request and on the merged tree, where the game data and a GPU are too.
The workflow file stays, disabled: `gh workflow enable CI` brings it back.

## 33. The compiler vectorizes the inner loops

`idSIMDProcessor` has one implementation, plain loops, so there is no
dispatch by processor. Its file alone is built with `-O3`, and for wasm with
`-msimd128`, which every browser with WebGPU has. Results stay the same to
the bit: no `-ffast-math`, sums keep their order.
Passed over: intrinsics, a second version to keep equal to this one.

## 34. The system's allocator, not id's

`Mem_Alloc()` is `malloc()` with counters. id's heap, the string pool and
the block allocators for triangles, sounds and events are gone: loading two
of the demo maps takes 10 and 13% less time without them, a timed demo
and the web build show no difference beyond the noise, and the heap of the
web build is a sixth smaller. The system's allocator is safe to use from
any thread, and AddressSanitizer sees every block, vertices included.
Strings can outlive `idLib::ShutDown()`.
`idBlockAlloc` stays for small objects of one type.
Passed over: another allocator from outside, as nothing measured asks for
one.

## 35. `OrthogonalBasis` keeps id's sign error until stage 4

`idVec3::OrthogonalBasis` is wrong for steep vectors, and ragdoll joints and
parallel lights are built with it. A fix (#67) moved ragdolls by up to two
units: the content was tuned with the error, so before the
`stage-2-modernized-idtech4` tag it stays, pinned by a test.

## 36. Render structs are cleared as bytes

`renderEntity_t` and its kind go through `ClearStruct()`, a `memset` with a
check that the struct survives it. The renderer looks for changes in them
with `memcmp`, so padding counts, and `= {}` may leave what was in it.
Passed over: comparing member by member, which every new member can be
forgotten in.

## 37. `idMath` has its own sine

The simulation compares angles exactly, and each C library rounds them in
its own way, so a page and a native server drifted apart. `idMath` computes
its trigonometry in double, with the polynomials of fdlibm, out of
operations that IEEE 754 defines to the last bit, and rounds the result.
Game code calls `idMath::Sin()`, never `sin()`, and sorts with `idSort()`,
which keeps equal elements in order.
Passed over: the double functions of the C library, which differ less, but
differ; a libm of our own for `exp` and `pow` too, as no simulation code
calls those.

## 38. No master server unless a player names one

id's master server is gone, but every dedicated server still announced
itself to its host name, and every client asked it for servers, keys and
updates. Whoever owns that name next would get to answer. `net_master0` is
empty now and can be set: with an address in it all of id's protocol works
as before, without one servers are found on the LAN or by address, and
nobody waits for a key check.
A server may offer a web page for an update, the engine no longer
downloads and runs one. It sets only cvars that are user info or synced
over the network.
Passed over: a master server of our own, which somebody has to run;
dropping the protocol, which a mod's community may still use.

## 39. Text is Latin-1 inside, UTF-8 outside

A character is one byte everywhere in the engine: in idStr, the fonts, the
console, the edit fields and id's data. SDL and the clipboard speak UTF-8,
`sys/` translates at that border and a character that Latin-1 lacks is
dropped. A terminal is such a border too.
Passed over: UTF-8 inside, which needs other fonts, and breaks every
`str[i]` and every string file of the original game.

## 40. A process ends without its static destructors

`Quit` and `Error` shut the engine down in its own order, then leave with
`_Exit` after flushing the files. The destructors of static objects ran
after that, in an order nobody chose, on allocators that were gone.

## 41. A signal quits from the main loop, a crash shuts down nothing

`SIGTERM`, `SIGINT` and `SIGHUP` leave a note that `Sys_GenerateEvents`
turns into `quit`. A crash prints the call stack and dies of its signal, so
there is a core dump and an honest exit code.
Passed over: id's way, `common->Quit()` out of the handler, which ran the
whole shutdown on broken memory and, for a signal in the middle of SDL's
event loop, inside SDL.

## 42. The LightWave loader reads only what is drawn

It takes points, polygons, texture coordinates, colors, and the name, color
and smoothing of the surfaces, and skips the rest of the file. id's was the
sample of the LightWave SDK: it also built the envelopes, clips, textures
and shaders, 3500 lines without a bounds check, and freed them again unread.
Every static model of the demo comes out the same to the last bit.
Passed over: bounds checks for all of the sample.

A static model that is damaged is a warning and the default model, in every
format. `.flt` height maps are gone, an experiment that only drew the
default material.

## 43. A damaged image is a missing image

TGA, BMP, PCX and JPEG are decoded with bounds checks. A file that is cut
off or lies about its size is a warning and the default image. id's decoders
ended the level, or read and wrote past their buffers.

Gone with the rewrite, as nothing used them: the partial image cache with its
background loading (off by default), the batch for an offline DDS compressor,
3D textures, and the generators of NV20 cards. DDS files still load, and
`image_writePrecompressedTextures` still writes them.

## 44. One path for lighting: no light scale, no CPU shadow projection

ARB2 was the only path left, but `r_renderer` still chose it, and code for
cards without vertex programs was still behind it: lighting vectors and
specular coordinates made on the CPU, shadow volumes projected on the CPU
(`r_useShadowVertexProgram 0`), and passes that brightened the screen after
lights beyond 1.0. id's ARB2 path set that limit to 999, where no light goes.
The cvars went with it, an old config that sets them does no harm.

## 45. The map document owns the level that is edited

The running game is a view of it: it gets every change and gives none back
on its own. id's in-game tools changed the live entity and the map file in
separate calls, and the two drifted apart.
Passed over: a copy in the editor only, as in Radiant, which can't show the
game; the live entities as the truth, which lose what the game doesn't read.

## 46. The editing API needs no running game

It is a library of the engine. The CLI, the editor and agents all use it, so
nothing can be done in one that the others can't do. `idGameEdit` stays as
the bridge to a live game.
Passed over: the API in the game module, which a mod can replace, and which
needs a level that runs.

## 47. One undo history per document, with an author on each step

A person and an agent work on the same document. Every operation records its
own undo, the caller can't forget it as in Radiant. A selection belongs to
one client.
Passed over: a history per user, where undoing an old step can break what
somebody else built on it.

## 48. The preview is live for what needs no compiler

Lights, entities and brushes show at once. Visibility, collision and the
navigation of monsters follow from a compile in the background.
Passed over: compiling after every change, which takes seconds on a real map;
a preview without the game's own code, which would not match the game.

## 49. Strict aliasing is on, vectors may alias

`-fno-strict-aliasing` is gone, decision 13 has ended. Bits are read with
`std::bit_cast` or `memcpy`, objects that were cast into each other have a
common base or a template. One view stays legal by declaration: `idVec2`,
`idVec3`, `idVec4` and `idVec6` are `ID_MAY_ALIAS`, because vertexes,
planes, matrices and the numbers of mods are read as vectors everywhere,
through `ToVec3()` and its kind.
Passed over: copies in place of the views, in all of the math and in the
interface that mods use.

## 50. Sanitizers check everything, across the module boundary too

No check is off, and every test halts at the first report. Buffer offsets of
OpenGL are numbers until the call that wants a pointer. Clang 21 took `vptr`
out of `undefined`, so `linux-asan` names it. It compares typeinfo by
address: the executable exports its typeinfo, a module takes it from there.
`idGameEdit` became an interface with an `idGameEditLocal`, as `idGame` is,
so that the engine has its typeinfo. A build with GCC goes without `vptr`:
it can't export types and keep the rest of a module's `idlib` hidden.

## 51. No download thread without downloads

`BackgroundDownload` had a thread that read files for the partial image
cache, which is gone (43), and refused every URL, as there is no HTTP
client. It refuses them at once now. The interface stays for a client that
can download.

## 52. sk4 has an `idCommon` of its own

`idCommonLocal` starts the whole engine and shuts it down after an error. In
`sk4` another `idCommon` starts only what an operation needs, prints only when
asked to, collects warnings and throws for `Error` and `FatalError`. So `sk4`
answers in milliseconds, and an error of the engine is an answer.
Passed over: parts of `idCommonLocal::Init` behind flags, which the engine and
the game don't need; parsing what `sktech4-headless` prints.

## 53. JSON strings are UTF-8, engine text is translated on the way

`idJson` keeps UTF-8 and is the border of decision 39: made from engine text it
translates, and a parameter with a character that Latin-1 lacks is an error
instead of losing it. Paths of the OS are not engine text and stay as they are,
so a project can be in a folder with any name.
Passed over: Latin-1 in `idJson`, which can't hold such a path.

## 54. A map is edited as text, by a parser of its own

`idEditMap` knows where each entity, key and number is in the bytes, and
replaces only those. `idMapFile` keeps values and drops comments, spelling
and the order of equal keys, `idLexer` has no offsets. Both stay as they are,
a test holds what `idEditMap` reads against `idMapFile`.
Nothing in the data says which keys name an entity: the game's code and
scripts look them up. So a rename follows a table of those keys, and reports
the other values that are the same name.
Passed over: to write maps again with `idMapFile`, which changes every line;
to rename whatever value is equal, `"model"` of another entity too.

## 55. One list of steps, undone per document

A rename in ten files is one step (47), but two maps that have nothing in
common need not wait for each other. Undo in a document takes back its last
step, unless a later step in another document of that step builds on it.
Passed over: a stack per document, which would tear such a step apart.

## 56. The session saves documents, an operation only changes them

An operation is a step of the history. When it is done the session writes the
files, all or none, and a dry run is the same without that: it can't show
something else than what would happen. A batch keeps its documents, so a dry
run of many lines works, too.
Passed over: `--dry-run` as a parameter that each operation has to respect; a
copy of the project to try things in.

## 57. Decls are an index of text, parsers only check

To list, show and change a decl nobody has to parse it, only to know where it
is. So `sk4` scans the text of all of them, 60 ms for the demo, and has no
trouble with parsers that load media or are in the game. The inheritance of an
`entityDef` is a few lines on top. Only `decl.check` starts the decl manager,
with a flag that keeps an `entityDef` from asking the game for its media. The
AAS compiler has one like it.
Passed over: `idDeclManager` for everything, which keeps no places, forgets
comments and doesn't see what isn't saved; loading the game module for the
three folders that it registers, and with it entities, scripts and physics.

## 58. A reference is certain, or it is only shown

Nothing in the files says that `"snd_open" "beep"` names a sound shader, the
code that reads it does. So there is a table for each kind of file, taken from
those parsers, and a rename changes what the tables know. Everything else that
is the same name, a string in a script for one, is shown and stays as it is.
Passed over: to replace the name wherever it is, as search and replace does.
Decls of different types share names: `monster_demon_imp` is a class, a model,
a ragdoll and a script object.

## 59. Compilers run in a process of their own

`map.compile` starts `sktech4-headless` with `+dmap` and reads what it prints.
`dmap` needs the game for the entities, keeps its state in globals, and ends
with an error in the middle of it. In a process of its own it can do that, or
be stopped by a time limit, and `sk4` or an editor goes on. Starting costs less
than a second. A test holds the texts that are read together with the compiler.
Passed over: to call `dmap` inside of `sk4`, which first has to start the game;
to give the compilers an output for programs, which changes the engine for what
a few patterns do.

## 60. The toolkit is a library without the engine

`toolkit/` has no `idStr`, no `common` and no cvars. The editor uses it with the
engine, the gallery and a web page of 1.6 MB without. It has UTF-8 and
`std::string` where the engine has bytes and `idStr`.
Passed over: a module on `idlib`, which would bring its heap, its `Error` and its
encoding into every program; to extend `ui/`, whose format belongs to the game.

## 61. An interface is described again, one event at a time

There is no second copy of the program's data to keep in step, and undo, a
script or another editor can change the data without telling the interface.
Known trouble of this style is a picture that is one step behind, and events
lost between two. So every event has a description of its own, and what it
changed is described again before anything is drawn. It costs 0.3 ms.
Passed over: objects with callbacks; one description per picture, as Dear ImGui
has it.

## 62. The described tree is kept, painting comes after

Widgets write into a tree, not into a list of triangles. So the layout sees all
before it places anything, the painter alone decides the look, and tests and
agents read the interface instead of pictures of it.
Passed over: to draw while describing, which needs sizes before they are known.

## 63. Layout in units, results in whole pixels

At 125 % a row is 27.5 pixels. Rounding in the shader or the painter gives gaps
and lines of two grey pixels, so the layout hands out whole ones, and what one
node loses the next one gets.
Passed over: floating positions with smoothed edges; whole scales only.

## 64. Letters in an atlas by size, fitted vertically

Interface text is small, and an atlas of distance fields is blurred there. A
picture for each size in use is sharp, and there are few sizes. The outlines are
moved to the pixel rows by our own few lines, as the hints of a font are more
than `stb_truetype` reads.
Passed over: distance fields (MSDF); FreeType and HarfBuzz, which are more code
than the toolkit, for scripts we don't promise.

## 65. In a page the toolkit takes events from the browser itself

Without SDL. The clipboard and input methods of a browser work with a text field
that has the focus. SDL has none on a canvas, so neither would work. The engine's
page keeps SDL. A page has one of the two, so the editor in a page (3.4) will
have to feed the engine from here.
Passed over: SDL for both.

## 70. Operations on maps speak of places in the world

The file has the planes of a brush relative to the origin of its entity, and
the points of a patch in the world. A caller of `sk4` sees neither: a brush for
a door is created where the door is. `idEditMap` keeps the coordinates of the
file, `EditMapQuery` and `EditMapChanges` translate for the operations and the
editor.
Passed over: coordinates of the entity, which a person or an agent has to
convert, and gets wrong for an entity with a `rotation`.

## 71. A brush that is no box is given by its corners

The smallest convex shape around them, so there is no wrong order and nothing
that is open. Planes, as the file has them, are easy to get wrong by a sign.
Passed over: the text of the map format as a parameter, which every caller
would have to learn; `file.write` can do that already.

## 90. A game that `sk4` plays is a process of its own

It crashes and hangs as games do, and `sk4` or an editor has to tell what
happened. It also boots like a player's, with nothing left out.
Passed over: the game inside of `sk4`, which has an `idCommon` that knows no
frames, and would need a renderer; an engine that is asked by a batch file of
the console, which can't look at the state and decide.

## 91. The channel to the game is an inherited socket

One end of a `socketpair` is file 3 of the engine. It is private without a
password, works in both directions, and ends when one side dies, so no game is
left behind. The engine takes no part of it without `com_remote`, which only a
command line can set.
Passed over: a network port, which others can reach; stdin and stdout, which
belong to the console of the engine and to whatever a driver prints.

## 92. Time in a remote game is a number of tics

`com_fixedStep` (decision 18) makes a frame a tic, and the engine waits for a
request before the next. So a test takes as long as it takes and always gives
the same result. `game.start` plays the 25 tics that the engine and the first
centering of the view need, so the first input counts.
Passed over: seconds and a game that goes on meanwhile. A slow machine would
see another game.

## 93. A test is a batch with a name

What was tried in a batch is pasted into a file, and the table of operations
checks and documents it. A program can write one, too.
Passed over: a language for tests, or Lua, which would be a second way to call
everything; scripts of Doom, which are part of the content that they test and
can't press a button; a wait for something without a limit.

## 94. Conditions are checked outside of the engine

`game.wait` asks for the entity after every tic. That is a round trip, a
fraction of a millisecond, and the engine stays with a few requests that are
simple.
Passed over: conditions in the engine, faster, but a second place that has to
know paths, comparisons and messages.

## 100. The editor changes documents, the scene follows

A tool runs an operation, and what is drawn is made of the document again. So an
undo, an agent and a drag look the same to the scene, and it can't differ from
what is saved. It has to be fast enough for each move of the mouse.
Passed over: to move the model and tell the document at the end, which is a
second way to change a level, with its own errors.

## 101. What changed is found by comparing

The scene keeps the text of each brush as a hash, and an id for each entity. After
a change it makes again what differs.
Passed over: to follow the hunks that the history tells of, which gives the same
with much more to get wrong: indices move, steps are undone in parts.

## 102. The window and the device are the toolkit's, the engine is a guest

The toolkit has input methods, the clipboard and scales of screens, in a page as
well (65). So the engine gets a device and never opens a window. Its frames end in
a texture that somebody names.
Passed over: the window of the engine with the interface over it, as a game does
it, and with it SDL in the page.

## 103. Each viewport is a frame of the engine

The renderer has one size for a frame, and the targets of the last few sizes are
kept. So several viewports need no change of the front end.
Passed over: all viewports in one frame as large as the window, which the renderer
could do with its rectangles of 640 x 480 units, and not to the pixel.

## 104. The editor draws its own lines

Grid, wireframe, outlines and handles are lines with a width, smooth, up to
100 000 of them, and most are the same in the next frame. They go into the frame
of the engine, with its depth.
Passed over: `DebugLine` of the engine, which is one pixel wide, has room for
16 384, and takes each of them again in every frame; an orthographic camera in
the renderer for the views from top and side, which only have lines.

## 105. A drag does the operation again from the start

`idEditGesture` takes back what the last move of the mouse did and runs the
operation with the whole distance. So a drag ends with what the same numbers on a
command line give, to the last bit.
Passed over: many small steps that become one, which add up their rounding, and
turn a brush on the grid into one that is almost on it.

## 106. No compiled files in the editor

A level is drawn from the map alone, in one area. It is the same before the first
compile and after a wall has moved. The price is that nothing is hidden behind a
wall, so more is drawn than in the game.
Passed over: `.proc` for what has not changed, which shows walls that are gone and
needs a way to know them.

## 107. The editor compiles with sk4

As a process, not by a call: the operation waits for the compiler, and in a page
there is a server at its place. What `sk4` answers is what the panel shows.
Passed over: to make `map.compile` one that goes on in the background, which a
command line doesn't need.

## 108. What isn't saved is copied to `.sk4/unsaved`

A session that saves by hand can lose hours in a crash. `idEditRecovery` keeps
whole texts and what they were made from, beside the project's files and never
over them, and the next session finds them. It is in `edit/`, for every program
that keeps a session open.
Passed over: the history as a journal, which is smaller and has to be replayed on
exactly the same file; autosave into the file itself, which an agent, Git and the
game would see half done.

## 109. A texture goes on over an edge as if the faces were unfolded

`texture.align` turns the face next to it into the plane of the first one, around
the edge they have in common, and reads the coordinates there. So an image has no
seam at any angle, and one can go around a room with it. Right and up are those of
somebody in front of the face, and a scale of 1 is that of decision 120: the
numbers mean the same on each face, unlike those of the map file.
Passed over: the numbers of the first face as they are, which fit only faces that
look the same way; a projection for several faces, which stretches the image on
those that are slanted.

## 110. A corner of a brush is named by its place

The file has planes and no corners, so a number for one would change with any
other edit. `brush.reshape` takes places in the world: brushes that touch have
the corner in common and move together, and so do the points of patches there.
Planes are made again from the corners that moved, the others stay to the bit.
What would be no convex brush any more is refused with the reason, and nothing
is repaired behind the user's back.
Passed over: numbers of corners; the hull of the new corners, as in some
editors, which loses the corners that went inside without a word.

## 111. A cap is a patch from the curve to a point

One patch for each end, whatever the tube looks like: its curve is that of the
tube, so there is no gap at any subdivision, and all rows end in the middle. The
corners outside of a bevel are filled the same way, towards the corner.
Passed over: a cap that is a grid with two curved sides, as in Radiant, which
needs another case for each shape and has thin triangles at its corners.

## 112. Faces are in the one selection, never next to whole things

A face is a brush and the number of its side, in the same list as entities and
brushes. So the outliner, undo, the material field and "Paint" have one thing to
ask. Selecting a face lets go of whole brushes and the other way around: with
both in it nobody could say what "move" or "delete" means.
Passed over: a mode for faces with a selection of its own, which one forgets that
one is in.

## 113. In a flat view points behind each other are one

A box has eight corners, and four of them from above. Dragging one there moves
the whole edge, as Radiant does, because a room is made in flat views and a
brush that leans by accident is seen too late. In the camera it is the one that
the user has clicked.
A cut goes straight into the picture, so a line is enough and not three points.

## 120. A texture on a new brush has two texels in a unit

So an image of 256 texels covers 128 units and one of 64 covers 32, along each
axis for itself. Counted in the three maps of the demo, 69 000 sides without
those of `textures/common`: 52 % have exactly this scale, the next one 3 %, most
others are fitted to a door or a step. 128 units are the most common size only
because most walls have 256 texels. The image is the one for editors
(`qer_editorimage`): where it differs from the color image it fits better.
Without an image it is 64 units, as before.
Passed over: 128 units for everything, which is right for 16 % of the sides.

## 121. Another process draws assets for `sk4`

`sktech4-preview` has the renderer, the game and a device, and answers over the
private channel of decision 90. `sk4` starts it when a picture is asked for and
isn't there. So `sk4` needs no GPU library, starts in milliseconds and survives a
driver. The code that draws is `preview/`, on top of `host/`: the editor uses it in
its own process, where the device and the engine are there already.
Passed over: a renderer in `sk4`, which every call would carry and a driver could
crash; the game over `game.picture`, which needs a map to put things into; a
renderer that is not the engine's, which would show materials as they are not.

## 122. A picture is named after what is in it

The name has a number made of the request and of the state of each decl and file
that one sees in the picture: textures, meshes, skins, what is inherited. A file
with that name is the right one, so nothing has to be thrown away after a change
and two processes can't disturb each other. The oldest ones go when there are 500.
Passed over: a time for the whole project, after which every change of a script
draws all pictures again; asking the engine which files it has read, which needs
the engine to run.

## 123. Assets are lit the same and not made brighter

One light for all, so that a dark wall is dark next to a white one: that is what
one wants to know. It is about as bright as white can be without losing the lines
in it.
Passed over: an exposure for each picture, which makes all of them the same grey.

## 124. The editor draws pictures of assets between two frames

For a few milliseconds of each, on its own thread and device, and not at all while
a view follows the mouse. They are in memory only: most take 1 to 4 ms, so a window
full of them is there within a second.
Passed over: the pictures of `sk4` from its cache, which need a second process with
the textures of the game; a thread, which the engine can't share its renderer with.

## 125. An asset is an entity of a class of the game

`asset.place` knows which one: `func_static`, `func_animate`, `func_emitter`. They
are there in every game on this engine, and its maps are full of them.
A figure gets `anim`, the pose that the editor shows, and not `start_anim`: it moves
only when a level asks for it.
Passed over: a class of our own for all kinds, which the original game wouldn't
load; to leave the choice to the editor, so that `sk4` and an agent have to know it
as well.

## 130. A page loads the blocks of files that are read, and waits for them

A level of the demo needs a third of its pack, and 256 KB is small enough for that.
A request that waits works in every browser, and the browser's cache answers the
second time. The engine and `edit/` read files as always.
Passed over: the whole game before the start, as in the engine's page, which is
461 MB in memory and half a minute on Wi-Fi; Asyncify or JSPI, by which anything
could run in the middle of a read; the editor in a Worker, where the file system of
the browser can wait, but input, the clipboard and the canvas need a second way.

## 131. The server of the editor is Node, without packages

It is there for the web build anyway, and its HTTP is used by many. What we have to
write is who may do what.
Passed over: HTTP in `sk4`, a parser of our own for what comes from outside; a
framework, for a dozen addresses.

## 132. The server trusts its own page only

By the names that the browser sends, `Host`, `Origin` and `Sec-Fetch-Site`, for
every request. A token is needed from the outside: on the machine itself it would
only protect from other users of it.
Whoever gets in all the same can change maps and nothing else: the server has a
list of what may be written. The engine takes the game's library, configuration
and scripts from the content of the project, so to write those is to run a program.
Passed over: a password, which people choose and use again; CORS, which keeps a
stranger from the answer, but not from the request; a list of what may not be
written, which has to know all that an engine ever loads.

## 133. A save names the version that it was made from

The server compares it with the file and replaces that in one step, one request
after another. The page waits for the answer as for a disk, so `edit/` and the
editor save as always, and what they call saved is on the disk of the server.
Passed over: to save in the background, where an error comes when the editor has
said that all is well; to lock files, which `sk4` and other editors don't know of.

## 134. One page has the project, and another can take it over

Two that save over each other are worse than one that has to ask. A stream from the
server to the page is the sign that it is there, so a tab that is closed or has
crashed frees the project by itself.
Passed over: a file as a lock, which stays after a crash; to refuse the second one
for good, as the first page may be open on another machine.

## 135. A level is played in a frame over the editor

The engine with its own memory, as the page of the engine has it: what a game does,
or how it crashes, can't touch a level that isn't saved, and closing the frame gives
all of it back.
Passed over: the game in the engine that the editor has already, which is what makes
it draw, and would have to be put back as it was; a tab of its own, which has to
load every block again.

## 140. A sample game has a module of its own

Dapple has no player, no entities and nothing of `game/`, so Doom 3 plays as
before and the sample shows what the engine alone gives. What it needed from the
engine is general: the place of the system's cursor, antialiasing on WebGPU.
Passed over: a mod with scripts, which can't be without Doom's player; a third
variant of `game/`, which would bring all of Doom for a board with nine things.

## 141. The rules of the sample don't look at the picture

Sun and shade are computed from simple shapes, the shadows that are seen come from
the renderer. So the whole game is played in `ctest` without a GPU, and a level is
solved by the script that makes it.
Passed over: to read the picture back, which is late, and different from one GPU to
the next.
