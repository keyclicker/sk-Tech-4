# Decisions

Newest last. Each entry: the choice, the reason, what it beat.

## 1. Modules move to the repository root under their old names

`neo/renderer` becomes `renderer`, and so on. Anyone who knows Doom 3
finds their way, and relative includes keep working.
Passed over: a new `src/`/`engine/` layout, which is nesting again.

## 2. The MFC editors go, the map compilers stay

Radiant and its siblings are Windows-only MFC and can't be ported.
Stage 3 writes a new editor. `dmap`, `runaas`, `roq` and `renderbump`
are portable and stay. The originals remain in the first commit.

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
