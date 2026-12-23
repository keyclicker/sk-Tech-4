# sk-Tech-4

id Tech 4, the Doom 3 engine, turned into a modern and portable one:
WebGPU, WebAssembly, C++23. The [roadmap](docs/roadmap.md) says where it
goes, the [plan](docs/plan.md) says where it is.

## Game data

None is included, and it stays covered by its own EULA. The engine runs
the full games, Doom 3 and Doom 3: Resurrection of Evil, patched to the
latest version, and the free Doom 3 demo.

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

## Origin

The tree starts from the "official" release: the Doom 3 source as it was
put on GitHub on November 22, 2011 by Timothee Besset, and forked from
there to the id Software account by Travis Bradshaw. Everything that was
removed since, such as the Windows editors, is in that first commit.

The release never contained the "depth fail" stencil shadow method, known
as "Carmack's Reverse".

## Licence

GPLv3 with id Software's additional terms, see [COPYING.txt](COPYING.txt).
Some files have their own licence: [third-party code](docs/third-party.md).
