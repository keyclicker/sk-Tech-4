# Plan

State of the work. Stages and goals: [roadmap.md](roadmap.md).
Reasons: [decisions.md](decisions.md).

Status: `[ ]` open, `[~]` in progress, `[x]` merged (with the PR).

## Now

Stage 1: the engine builds and runs headless. Next, a window and a
picture on Linux.

## Stage 1: engine foundation

Done when all of these hold:

- A clean checkout builds with CMake presets for Linux x86-64 and web.
- `game/demo_mars_city1` from the Doom 3 demo is playable in Chromium
  on WebGPU: world, shadows, GUIs, sound, input, saves.
- The same map runs natively on OpenGL and on WebGPU, and the two
  backends' screenshots match within a set tolerance.
- CI builds both targets and runs the tests that need no game data.

Cleanup and build

- [x] 1.1 Flatten `neo/`, remove legacy platforms, IDE projects, Maya,
      MFC editors, bundled curl and OpenAL (#2)
- [x] 1.2 CMake, 64-bit clean, dedicated server boots on the demo data
      (#5)
- [x] 1.3 CI: build and test on every PR (#6)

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
- [ ] Tag `stage-1-foundation`

## Stage 2: codebase modernization

Detailed when stage 1 closes. Outline:

- [ ] 2.1 `clang-format` over the whole tree, enforced in CI
- [ ] 2.2 `clang-tidy`, strict warnings, sanitizer builds in CI. Turn on
      the warnings `cmake/options.cmake` turns off, drop
      `-fno-strict-aliasing` and the `vptr` and `null` exceptions
- [x] 2.3 Unit tests for `idlib` (#19), golden tests for the compilers,
      scripts and the simulation (#20). What they found is in
      [known-bugs.md](known-bugs.md)
- [ ] 2.4 Module by module to C++23: `idlib`, `framework`, `cm`,
      `renderer`, `sound`, `ui`, `game`, `d3xp`, `tools`
- [ ] Tag `stage-2-modernized-idtech4`

## Stage 3: developer tooling and editor

Detailed when stage 2 closes. Outline:

- [ ] 3.1 CLI, JSON in and out: projects, build and run, assets,
      scenes, tests
- [ ] 3.2 UI toolkit on WebGPU, standalone
- [ ] 3.3 Editor: viewports, outliner, inspector, asset browser
- [ ] 3.4 Self-hosted web editor
- [ ] Tag `stage-3-editor`

## Open questions

None.
