# sk-Tech-4

id Tech 4, the Doom 3 engine, turned into a modern and portable one:
WebGPU, WebAssembly, C++23. The [roadmap](docs/roadmap.md) says where it
goes, the [plan](docs/plan.md) says where it is.

## Game data

None is included, and it stays covered by its own EULA. The engine runs
the full games, Doom 3 and Doom 3: Resurrection of Evil, patched to the
latest version, and the free Doom 3 demo.

The demo is a self-extracting archive. The engine needs the
`demo/demo00.pk4` from it, in a directory of its own.

## Build

Linux on x86-64, CMake 3.28, Ninja, ccache, and GCC or clang with C++23.
CMake downloads SDL3 and builds it in. For `sktech4`, the client with a
window, it needs the headers of the desktop, on Debian and Ubuntu:

```sh
sudo apt install libasound2-dev libpulse-dev libpipewire-0.3-dev \
	libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev \
	libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev \
	libdecor-0-dev libegl-dev libgl-dev
```

`-DSKTECH4_CLIENT=OFF` leaves it out, and then only `libgl-dev` is needed.

```sh
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

`linux-debug` has asserts, `linux-asan` has the address and undefined
behaviour sanitizers, `linux-static-game` links the game in instead of
loading `base.so`.

## Run

`sktech4` is the game, `sktech4-headless` is the same without video,
sound and input, `sktech4ded` is the dedicated server. `fs_basepath` is
the directory that has `base/` or `demo/` in it: with only the latter,
the demo runs.

```sh
cd build/linux-release

./sktech4 +set fs_basepath <data>

./sktech4-headless +set fs_basepath <data> \
	+map game/demo_mars_city1 +wait 300 +quit

./sktech4ded +set fs_basepath <data> +set net_LANServer 1 \
	+set si_map game/demo_mars_city1 +spawnServer

./sktech4-headless +set fs_basepath <data> \
	+dmap game/demo_mars_city1 +quit
```

The first run is fullscreen, alt-enter switches. `r_mode` is the size:
the desktop's (-2), `r_customWidth` by `r_customHeight` (-1), or one of
`listModes`. Ctrl-alt-` opens the console.

`dmap` writes to `fs_savepath`, which is `~/.doom3` by default. The demo
has no multiplayer assets, so nobody can join its server.

## Layout

| Directory   | What it is                                           |
| ----------- | ---------------------------------------------------- |
| `idlib`     | Containers, math, strings, parsers                   |
| `framework` | Console, file system, declarations, session, network |
| `cm`        | Collision models                                     |
| `renderer`  | Front end and OpenGL back end                        |
| `sound`     | Sound system and software mixer                      |
| `ui`        | In-game GUIs                                         |
| `game`      | Doom 3 game code                                     |
| `d3xp`      | Resurrection of Evil game code                       |
| `sys`       | Platform layer                                       |
| `tools`     | Map compilers                                        |
| `external`  | Vendored codecs                                      |
| `cmake`     | Compiler options and the game module function         |
| `tests`     | Tests that need no game data                         |

## Origin

The tree starts from the "official" release: the Doom 3 source as it was
put on GitHub on November 22, 2011 by Timothee Besset, and forked from
there to the id Software account by Travis Bradshaw. Everything that was
removed since, such as the Windows editors, is in that first commit.

The release never contained the "depth fail" stencil shadow method, known
as "Carmack's Reverse", because of a patent. The patent expired in 2019 and
the method is in now.

## Licence

GPLv3 with id Software's additional terms, see [COPYING.txt](COPYING.txt).
Some files have their own licence: [third-party code](docs/third-party.md).
