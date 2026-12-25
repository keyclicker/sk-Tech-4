# Plan

State of the work. Stages and goals: [roadmap.md](roadmap.md).
Reasons: [decisions.md](decisions.md).

Status: `[ ]` open, `[~]` in progress, `[x]` merged (with the PR).

## Now

Stages 1-3 are done. Stage 3 added tools next to the engine: a CLI for people
and agents (3.1), a UI toolkit (3.2) and a level editor, in a window (3.3) and
in a browser (3.4). The engine still draws and simulates the same as before it.

Next is stage 4, which may break compatibility with id Tech 4. It has no plan
yet.

Input for that plan: [other-games.md](other-games.md), what fought back when a
game that is no shooter was made on the engine (#153). The game is
[Dapple](../samples/dapple/README.md).

## Stage 1: engine foundation

Done when all of these hold:

- A clean checkout builds with CMake presets for Linux x86-64 and web.
- `game/demo_mars_city1` from the Doom 3 demo is playable in Chromium
  on WebGPU: world, shadows, GUIs, sound, input, saves.
- The same map runs natively on OpenGL and on WebGPU, and the two
  backends' screenshots match within a set tolerance.
- Both targets build, and the tests that need no game data pass.

Cleanup and build

- [x] 1.1 Flatten `neo/`, remove legacy platforms, IDE projects, Maya,
      MFC editors, bundled curl and OpenAL (#2)
- [x] 1.2 CMake, 64-bit clean, dedicated server boots on the demo data
      (#5)
- [x] 1.3 CI: build and test on every PR (#6). Off since, see decision
      32

Native reference (the baseline everything is compared with)

- [x] 1.4 SDL3 platform layer: window, GL context, input, audio (#8)
- [x] 1.5 OpenGL renderer runs the demo. ARB2 path only (#11)
- [x] 1.6 Regression harness: fixed camera, fixed time, screenshot,
      image diff (#13)

Web

- [x] 1.7 Emscripten build, engine boots headless in Node or a browser
      (#9)
- [x] 1.8 Browser platform layer: main loop, data loading, input,
      audio, persistent saves (#14)

WebGPU

- [x] 1.9 Backend interface between the renderer front end and OpenGL.
      Steps S1-S7 of rendering.md: S1 (#7), S2 (#10), S3 (#12), S4 (#15),
      S5 (#16), S6 (#17), S7 (#18)
- [x] 1.10 WebGPU backend: device, images, buffers, GUI drawing (#21)
- [x] 1.11 WebGPU backend: depth, interactions, stencil shadows, fog,
      post-process (#22), debug tools (#23)
- [x] 1.12 ARB program to WGSL translator, for mods' own shaders (#3)
- [x] **First milestone:** a Doom 3 map renders in a browser (#26)
- [x] 1.13 Native WebGPU through wgpu (#21), compared with OpenGL (#24)
- [x] Tag `stage-1-foundation`

Not checked, for lack of data or machines: the retail games, `d3xp`'s own
maps, a full multiplayer match, Firefox and Safari, GPUs other than the
Radeon 890M, sound by ear.

## Stage 2: codebase modernization

Done when all of these hold:

- One style in the whole tree, checked by `clang-format`.
- No warnings from GCC or clang, nothing from the enabled `clang-tidy`
  checks, no sanitizer reports. No blanket exceptions are left in
  `cmake/options.cmake`.
- Every entry of [known-bugs.md](known-bugs.md) is fixed, or says why it
  must stay.
- Every module had its pass by hand, and its public headers say what each
  class is for.
- Pictures, golden files and `game_state.py` are the same as at
  `stage-1-foundation`, except for fixes that were meant.

Whole tree, one at a time, nothing else open meanwhile

- [x] 2.1 One game tree: merge `d3xp/` into `game/` (#30)
- [x] 2.2 `clang-format` over the whole tree (#31)
- [x] 2.3 Mechanical `clang-tidy` pass (`nullptr`, `override`, `using`,
      ...), with the check (#32)

Safety net

- [x] 2.4 Unit tests for `idlib` (#19), golden tests for the compilers,
      scripts and the simulation (#20)

By hand, module by module: warnings on, C++23, bugs, dead code, names,
comments. `idlib` goes first, the rest in parallel

- [x] 2.5 `idlib` (#40, #45, #51, #54, #58, #62, #63, #65, #66). Left:
      `OrthogonalBasis` keeps its bug (decision 35), `SetupCone` until
      somebody checks real content; `Matrix.cpp`, `Parser.cpp` and
      `Frustum.cpp` still have functions of hundreds of lines
- [x] 2.6 `framework`, `sys` (#37, #39, #53, #56, #59). Left:
      `idSys` keeps the FPU and memory calls that `idlib` and `game` use
- [x] 2.7 `cm`, `tools` (#44, #47, #48, #61). Left: the entries in
      [known-bugs.md](known-bugs.md) that change maps; most state of `dmap`
      and the state of the AAS compiler are still globals
- [x] 2.8 `renderer` (#42, #70, #72, #75, #76, #77, #80, #81, #82). Left:
      state of the shadow volumes and of `shadowopt3` in globals;
      `tr_guisurf`, `tr_subview` and `MegaTexture` were only skimmed;
      `ParseStage` and `ParseMaterial` have hundreds of lines
- [x] 2.9 `sound`, `ui` (#71, #74, #78). Left: a save restores the focus
      of a child window only one level deep; `markerDef` and `renderDef`
      have no test; the sound clock overflows after 13.5 hours
- [x] 2.10 `game`: entities, player, weapons, multiplayer (#34, #41, #43,
      #50, #52, #55, #57). Left: `new` and `delete` by hand in most
      entities; the long functions of `MultiplayerGame.cpp`, `Projectile.cpp`,
      `Fx.cpp` and `IK.cpp`; saves of multiplayer items; the `game` entries
      in [known-bugs.md](known-bugs.md), which change the simulation
- [x] 2.11 `game`: `ai`, `anim`, `script`, `physics`, `gamesys` (#35, #36,
      #38, #46). Left: raw `new` and `delete` in `Anim_Blend.cpp`,
      `Script_Program.cpp` and `AAS_routing.cpp`; the long functions of
      `AI.cpp` and `Physics_AF.cpp`

Closing

- [x] 2.12 The same simulation in the browser and natively: `idMath` must
      not depend on the C library's rounding (#68, #81). Left: `exp()`,
      `log()` and `pow()`, which no simulation code calls
- [x] 2.13 Strict aliasing on, no sanitizer exceptions (#83, #86, #87, #88,
      #89)
- [x] An independent review of what no test covers: multiplayer, saves, the
      expansion, sound, GUIs, mods, odd files. Three slips, fixed (#90)
- [x] Tag `stage-2-modernized-idtech4`

Not checked, for lack of data or machines: the same as in stage 1.
Multiplayer was played with two clients over loopback, in both games.

## Stage 3: developer tooling and editor

Detailed when stage 2 closes. It starts with research, before anything
is designed:

- [x] 3.0 Study id's own editors, which stage 1 removed. The result is
      [editor-research.md](editor-research.md): what to keep, a verdict per
      tool, and the open questions that 3.1-3.4 have to answer (#84).
      The MFC layer is not carried over. Our own UI on WebGPU takes its
      place and shares the engine's graphics context
- [x] Fix the bugs the study found in what is still here: a `.reg` file
      that overwrites its whole map, `saveLights` writing defaults, exact
      types in `g_editEntityMode`, flags of tools that are gone (#93)

Decided from the study: decisions 45-48.

Outline:

- [x] 3.1 CLI, JSON in and out, and the editing API below it. Design:
      [cli.md](cli.md)
      - [x] 3.1.1 `edit/`, `sk4`, operations, batch, projects, run (#92,
            #94, #95, #99)
      - [x] 3.1.2 Lossless maps, history, entities, brushes, patches
            - [x] The library: documents and history (#96), maps (#97),
                  geometry (#98)
            - [x] Documents of a session, dry runs, atomic batches (#100)
            - [x] The operations on top of it: maps and entities, brushes and
                  patches (#102, #103, #104)
      - [x] 3.1.3 Assets
            - [x] Find, show and check decls, show classes (#101)
            - [x] Change and rename decls, references (#105)
            - [x] Images, models, sounds, compilers (#106)
      - [x] 3.1.4 The running game
            - [x] Design, entities as JSON, a game that takes requests (#113,
                  #114, #115)
            - [x] Step, input, state, pictures, conditions (#116, #117)
            - [x] Tests of a project (#118)
      - [x] 3.1.5 What a level without an editor was missing
            - [x] Limits of long lists, the scale of new textures (#126, #127)
            - [x] Pictures of assets (#134, #135)
- [x] 3.2 UI toolkit on WebGPU, standalone: [toolkit.md](toolkit.md)
      - [x] 3.2.1 Design (#107)
      - [x] 3.2.2 Core: tree, layout, input, focus (#108)
      - [x] 3.2.3 Drawing: renderer, text, pictures to compare with (#109)
      - [x] 3.2.4 Widgets: fields, menus, lists, areas (#110)
      - [x] 3.2.5 Gallery, in a window and a page (#111)
- [x] 3.3 Editor: [editor.md](editor.md)
      - [x] 3.3.1 Design (#112)
      - [x] 3.3.2 The scene in viewports, cameras, grid (#119-#122)
      - [x] 3.3.3 Selection, outliner, inspector (#124)
      - [x] 3.3.4 Tools: move, rotate, scale, create, undo, save (#129)
      - [x] 3.3.5 Problems, compile, run (#132)
      - [x] 3.3.6 Faces, textures, points of patches (#140-#145)
      - [x] 3.3.7 Asset browser
            - [x] To look at, and to paint with (#137)
            - [x] Models, entities and particles into a view (#138)
            - [x] A field of the inspector takes an asset (#139)
      - [ ] Later: a lit view of a whole large level draws 21 000 surfaces, 48 ms
        a frame where the goal is 33
- [x] 3.4 Self-hosted web editor: [editor.md](editor.md), "In a page"
      - [x] The editor in a page, to look at (#146)
      - [x] Save, recover, one user at a time (#147)
      - [x] Compile and play (#148)
- [x] Tag `stage-3-editor`

## Open questions

None.
