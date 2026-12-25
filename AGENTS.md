# sk-Tech-4

id Tech 4 (Doom 3, GPLv3) turned into a modern, portable engine:
WebGPU, WebAssembly, C++23. Stages 1-2 modernize it with its soul
intact, stages 3-5 grow a successor.

- [docs/roadmap.md](docs/roadmap.md): the vision and the stages. The
  user's words, don't edit without them.
- [docs/plan.md](docs/plan.md): what is done, what is next. **Read
  first, update it in the PR that changes the state.**
- [docs/decisions.md](docs/decisions.md): choices made, and what they
  beat. Append, don't relitigate.

## Rules

- Existing Doom 3 content and mods keep working, and look and play the
  same. Stage 3 adds tools next to the engine and changes the engine only
  where a tool needs it.
- An operation of the editor or the CLI is written once, in `edit/`:
  [docs/cli.md](docs/cli.md).
- New code is C++23, in the spirit of Scott Meyers. Match the module you
  are in: `idFoo` classes.
- Tools decide the style. Before a commit run
  `scripts/tidy.py --fix` (`clang-tidy` 21, reads the flags of a configured
  `linux-asan`, 2 min at first and then seconds), then `scripts/format.py`.
- Keep it portable: platform calls only in `sys/`, graphics API calls
  only in that API's backend and in `toolkit/webgpu`.
- No feature of a later stage, no speculative abstraction, no quick
  hack left for later.
- Keep id's copyright headers. Code taken from another GPL port says so
  in the file and in the PR.
- Never commit game data, screenshots of it, or anything made from it.
  This repo is public.

## Workflow

- One task, one PR. Branch `agents/<area>-<slug>` from a fresh
  `origin/master`, in `~/worktrees/sk-Tech-4/`.
- Titles are Conventional Commits, 72 chars at most. The footer is
  `Assisted-by: <model>` and nothing else.
- A PR says what was run to check it, and what was not checked.
- GitHub CI is off, the checks run here. Before a PR: `ctest` in
  `linux-release` (GCC), `linux-asan` (with `CC=clang CXX=clang++`) and
  `web-release`, `scripts/format.py --check`, and `scripts/tidy.py` on
  the changed files. The lead runs them on the merged tree.
- The machine is shared. Builds and long checks go through
  `scripts/heavy.sh <command>`: one at a time over all worktrees, on half
  of the CPUs and 60% of the memory, with a `ccache` they share. No `-j`,
  no clean builds. TypeSanitizer takes 5-7 GB per file: `SKTECH4_JOBS=2`.
- While working, build `linux-release` and test what the change touches.
  The full set runs once, on the tip of a stack.
- One worktree per agent. Remove it, and your files in `/tmp`, when the
  work is pushed.
- The lead reviews and squash merges.

## Build and test

```sh
cmake --preset linux-asan
scripts/heavy.sh cmake --build --preset linux-asan
scripts/heavy.sh ctest --preset linux-asan

ASAN_OPTIONS=handle_segv=2 build/linux-asan/sktech4-headless \
	+set fs_basepath ~/assets/doom3-demo \
	+map game/demo_mars_city1 +wait 300 +quit
```

The web build needs Emscripten, and runs in Node as well:

```sh
scripts/setup-emsdk.sh && source <main checkout>/.emsdk/emsdk_env.sh
cmake --preset web-debug && scripts/heavy.sh cmake --build --preset web-debug
SKTECH4_DATA=~/assets/doom3-demo ctest --preset web-debug

node web/node.mjs build/web-debug/sktech4-headless.mjs \
	~/assets/doom3-demo /tmp/save +map game/demo_mars_city1 +wait 300 +quit

# the page, on http://localhost:8080
node web/serve.mjs build/web-debug/www
```

- `ctest` plays the demo in the page too, after
  `npm install --prefix tests/web`. `SKTECH4_CHROMIUM` names the browser.
  It needs a GPU that Chromium lets WebGPU use, and is skipped without.
- The page hands `?args=+devmap game/demo_mars_city1` to the engine.
- On the web a map change returns before the map is loaded. What has to
  follow it goes into `idSessionLocal::FinishMapChange`.

- WebAssembly traps when a function is called through a pointer of
  another type. Never cast one, `static_cast` finds the mistake.
- Saved games hold script objects with pointers in them. A native save
  starts its level from the beginning on the web, and the other way.
- The free Doom 3 demo lives in `~/assets/doom3-demo/`, outside git.
- A change to the engine or the game runs the demo map in `linux-asan`
  before the PR, headless and with `sktech4ded`.
- `sktech4ded` has no `map` command and still exits 0. Load a map with
  `+set net_LANServer 1 +set si_map <map> +spawnServer`, then look for
  `entities spawned` in the log. An exit code alone proves nothing.
- `sktech4` needs no desktop: `SDL_VIDEO_DRIVER=offscreen` renders on the
  GPU, `SDL_AUDIO_DRIVER=dummy` keeps it quiet, and `disk` writes the
  mix to `SDL_AUDIO_DISK_OUTPUT_FILE`.
- A change to the renderer must not change a pixel, unless it means to:

  ```sh
  scripts/screenshots.py run /tmp/before      # build of origin/master
  scripts/screenshots.py run /tmp/after --against /tmp/before
  ```

  67 views in 20 s, `--binary` and `--backend` pick what draws,
  `--max-delta` and `--max-percent` allow a difference. Look at the
  pictures in `/tmp/after/diff`: before, after, difference. They are game
  data, keep them out of git. New views go into
  `tests/screenshots/views.toml`, at the end of a session. Brightness and
  gamma are not in a screenshot.
- `+set r_backend webgpu` draws with WebGPU. A change to either backend
  compares the two, with the tolerance that was measured for them:

  ```sh
  scripts/screenshots.py run /tmp/gl --backend gl
  scripts/screenshots.py run /tmp/webgpu --backend webgpu \
  	--against /tmp/gl --max-delta 1 --max-percent 0.2
  ```

  An error of WebGPU ends a debug build and fails this script.
- To compare the page with a native build, set `s_constantAmplitude 0.5`
  in both. How loud a sound is shakes the camera and dims lights, and the
  two hear it at different moments.
- `build/linux-release/sk4` looks into game data without a script of your own.
  It answers in milliseconds, with JSON in a pipe, and an error has a code and
  a hint. What the engine prints is in stderr. `sk4 --help`, `sk4 describe`:

  ```sh
  export SKTECH4_DATA=~/assets/doom3-demo
  sk4 file find "maps/*.map" 2>/dev/null
  sk4 file read def/player.def --output text 2>/dev/null
  sk4 project create /tmp/try --startMap game/demo_mars_city1
  sk4 --project /tmp/try project run --headless --timeout 60 \
  	+set fs_savepath /tmp/try/save +wait 300 +quit
  ```

  Unlike the exit code of the engine, that of `project run` tells if a map
  didn't load.
- `sk4 batch` plays a game step by step, without a clock: `game.start`,
  `game.input`, `game.wait`, `game.get`, `game.picture`. `sk4 test run` does it
  from files. Look at a bug of a level or of the game this way first.
- A new operation goes into the table of its noun in `edit/*Operations.cpp`,
  with a test in `tests/cli/cli_test.py`. Then run `scripts/cli_reference.py`.
  Sources of `edit/` and `cli/` begin with `edit/precompiled.h`.
- `toolkit/` knows nothing of the engine: [docs/toolkit.md](docs/toolkit.md). Look
  at what you change there, the gallery draws without a window. The commands are
  in `toolkit/gallery/main.cpp`:

  ```sh
  build/linux-release/sktech4-toolkit --script - <<-end
  	click dropdown:Quality
  	picture /tmp/a.png
  end
  build/linux-release/sktech4-toolkit --measure

  # after a change that is meant, then look at tests/toolkit/expected
  PICTURES_UPDATE=1 ctest --preset linux-release -R toolkit-pictures

  # the page, on http://localhost:8080
  node web/serve.mjs build/web-release/toolkit-www
  ```

- `tests/idlib` expects today's behaviour. A checksum that fails after a
  refactoring means the behaviour changed: fix the code, not the number.
  Bugs that stay for now are in `docs/known-bugs.md`.
- `tests/golden` runs the engine on `tests/data`, content of our own, and
  compares with `tests/golden/expected` to the last bit. A change that is
  meant: `GOLDEN_UPDATE=1 ctest --preset linux-release -R golden`, then
  read the diff. The web build compares with the same files in Node.
- A refactoring of game code must not change the simulation. Prove it on
  the demo maps, 7 s in `linux-release`. The dumps are game data too:

  ```sh
  scripts/game_state.py run /tmp/before       # build of origin/master
  scripts/game_state.py run /tmp/after --against /tmp/before
  ```

- `editor/` is the level editor: [docs/editor.md](docs/editor.md). Nothing
  includes it. A robot uses it without a window, the commands are in
  `editor/main.cpp`. Pictures for a PR come from `tests/editor/studio`, a level
  of our own:

  ```sh
  build/linux-release/sktech4-editor studio --data tests/data \
  	--project tests/editor/studio --script - <<-end
  	click Lit
  	picture /tmp/a.png
  end
  build/linux-release/sktech4-editor game/demo_mc_underground --measure
  ```

- The editor in a page needs both `linux-release` and `web-release`:

  ```sh
  node web/edit.mjs tests/editor/studio --data tests/data
  node tests/web/editor_test.mjs build/web-release/editor-www /tmp/pictures
  ```

- `samples/dapple` is a game of its own, not Doom: its module, its content, its
  page. A change to `idGame`, `idGameEdit` or the renderer has to keep it alive:

  ```sh
  ctest --preset linux-release -R dapple      # a robot plays all of it
  cmake --preset web-dapple && scripts/heavy.sh cmake --build --preset web-dapple
  node samples/dapple/tests/page_test.mjs build/web-dapple/dapple-www
  ```

- New source files go into the `CMakeLists.txt` of their directory.
- `base.so` and `d3xp.so` have their own copy of `idlib` and its state.
- Servers are announced to and looked up at a master server only if
  `net_master0` names one. `net_LANServer 1` limits a server to the LAN.
