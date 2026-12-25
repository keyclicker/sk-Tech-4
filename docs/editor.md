# The editor

How plan item 3.3 is built. Background: [editor-research.md](editor-research.md),
[cli.md](cli.md), [toolkit.md](toolkit.md), decisions 45-48 and 100-107.

A level as the game shows it, to look at and to change, with everything that
`sk4` can do under it.

```
 outliner, inspector, viewports, tools        editor/
      |              |              |
      | operations   | the scene    | lines, handles
      v              v              v
 session, documents  render world   editor/webgpu/
      edit/          engine, game        |
                          \              |
                           one device, one window: toolkit/
```

## Modules

- `editor/`: a library and the program `sktech4-editor`. It uses `edit/`, the
  toolkit and the engine, and none of them knows it: `scripts/check_seam.py`
  checks that. The engine builds and runs without it (`SKTECH4_EDITOR`).
- `editor/webgpu/`: the only place that knows WebGPU. It keeps a texture for each
  viewport and draws lines.
- `host/`: the engine as a guest of a program that draws with it. It starts the
  engine on the device of the toolkit and lets figures stand. Only such programs
  use it, and it doesn't know them.
- `preview/`: pictures of assets on top of `host/`, for the asset browser and for
  `sk4`: [cli.md](cli.md).
- The engine starts as in `sk4`, with an `idCommon` that throws, and in addition
  the renderer and the game module. No session, no sound, no console, no
  configuration of the player.

## Who owns what

| | Owner |
| --- | --- |
| The level | the document, `idEditMap` |
| Undo, who did what | the history of the session |
| What is selected, cameras, the grid, the layout of the window | the editor |
| Polygons, bounds, what a ray hits | made of the document |
| Render world: models, lights | made of the document |

**Nothing goes back.** A drag doesn't move a model and then the document: it
changes the document, and the model follows. So undo, an operation of an agent
and a drag are the same thing for the scene.

- After a change the scene compares: entities by id, brushes and patches by their
  text. What is the same stays. World brushes are put together in cubes of 2048
  units, and only a cube with a change is made again.
- `idGameEdit` of the game turns keys into lights and models, with the defaults
  of the class. So a mod's entity looks as in the mod.
- No `.proc` is read, so a map that was never compiled opens like any other.
  `idRenderWorld::InitGrid` divides space into cubes instead of rooms, so that a
  light only looks at what is near it. There is no visibility: everything in the
  view is drawn, and a mirror shows nothing.
- An entity with brushes is turned by "rotation" only. "angle" is the direction
  of a door, as for the game.

## Changing

Every change is an operation, by name, through `idEditSession::Run`. What the
editor needs beyond `sk4` is in `edit/`:

- `EDIT_SAVE_BY_HAND`: changes stay in the documents until the user saves.
- `idEditGesture`: a drag. Each move of the mouse takes the last try back and does
  the operation again with the whole distance. The result has no rounding of a
  hundred small steps, and is one step of undo. Escape takes it back.

A selection has entities by id, brushes and patches of the world by index, or
faces: sides of brushes, and patches again, of the world or of an entity. When
brushes are added or removed the indices move with them.

## Saving

Nothing is written before the user saves, so three things must not lose work.

- **A crash.** `idEditRecovery` copies what isn't saved to `.sk4/unsaved` of the
  project, ten seconds after a change at the latest, never during a drag and
  never over a file of the user. The next start offers it. A save, or a
  deliberate "don't save", removes it.
- **The end.** Closing with unsaved changes asks.
- **Somebody else**, an agent with `sk4` for one. The editor looks at its file
  every two seconds. If nothing was changed here it takes the new one, as a step
  that can be undone, and entities keep their ids. If something was, it asks
  which of them counts. A save never writes over a file that it hasn't seen.

All of it is in `edit/`, for any program that keeps a session open for long.

## The window

Areas of the toolkit, each shows what its user wants there. At the start:

```
 File  Edit  Add  View  Level  Help       maps/game/room.map *
+--------------+-----------------------------+------------------+
| Outliner     | Camera          Lit  Grid 8 | Inspector        |
| search       |                             | light_3          |
|  light    12 |                             |  Transform       |
|   light_1    |                             |  light           |
|   light_2    +--------------+--------------+  inherited       |
|  func_door 3 | Top          | Front        |                  |
+--------------+--------------+--------------+------------------+
 2 selected  Moved 2 things                    12 warnings  Saved
```

- **Viewport**: camera, top, front or side. Lit with the lights of the level,
  evenly lit, or wireframe.
- **Outliner**: entities by class, with a search in names and classes. A flat view
  that doesn't have the one that is chosen goes there. Brushes of the world are
  not in the list: nobody looks for number 2311.
- **Inspector**: the keys that the entity has, then those of its class by
  `class.show`, with type and help. An inherited value is grey and says where it
  comes from. Changing one sets it, a button takes it back. With several
  selected, a value is shown if they agree, and set for all.
- **Texture**, a part of the inspector for faces, brushes and patches. It has the
  scale, turn and place of the image as numbers, those of the face that was
  selected last, and buttons: fit, turn, mirror, copy, paste, align.
- **Patch**, another part, for patches: columns and rows, flip, cap.
- **Problems**: `map.check` and what the compiler said. A click goes there.
- **Assets**: the asset browser, see below.
- **Keys**: every shortcut. The menus show them, too.

## Mouse and keyboard

Nothing is only on a key, and nothing needs a mouse with more than two buttons.

| | |
| --- | --- |
| left | select. Again at the same place: what is behind |
| shift + left | add or take away |
| left drag | on a handle, or on what is selected: the tool. Else a box, with shift always |
| right click | a menu for what is selected, and to add something there |
| right drag | look around, with W A S D Q E fly (camera), pan (top, front, side) |
| middle drag, alt + left drag | orbit the selection (camera), pan |
| wheel | closer, farther. While flying: speed |
| G R S | move, rotate, scale at the mouse. Then X Y Z for an axis, digits for a distance, enter or click, escape |
| 1 2 3 4 5 6 7 | tool: move, rotate, size, draw a brush, faces, points, cut |
| left with the faces tool | in the camera: select a face. Drag it: along its normal |
| ctrl + left with it | go on with the texture of the selected face on this one |
| left with the points tool | choose a corner, the middle of an edge or a point of a patch, shift for more. Drag it, or its arrows. A drag beside of them is a box |
| left drag with the cut tool | a line to cut along: in a flat view, or on a face in the camera |
| ctrl + C, ctrl + V | copy the look of a face, paste it |
| ctrl while dragging | the grid the other way: off, or on |
| [ ] | grid smaller, larger |
| F | look at the selection |
| B, shift + B | the asset browser, instead of the lower views. What the selection is made of, in it |
| shift + D, delete | duplicate, delete |
| ctrl + Z, ctrl + shift + Z, ctrl + S | undo, redo, save |
| arrows, page up, page down | nudge by the grid, for faces their texture |
| F5, F7, ctrl + F5 | play, compile, compile and play |
| F1 | this list |

G R S, X Y Z and shift + D are Blender's, the right button and the arrows are
Radiant's, 1-7 follow neither.

The brush tool draws patches, too: flat, bevel, end cap, cylinder, along the view.
Where the drag begins is the inside of a bevel and the open end of an end cap, so
nothing has to be turned afterwards.

## The asset browser

All materials, models, entities and particles of the game by the look: folders,
a search in names, and a grid of pictures with name and size. Choosing a material
also makes it that of the next brush, and "Paint" or a double click gives it to
the selection. "Show in assets" goes the other way: to the material of a brush, the
model of an entity, or its class.

A picture is dragged into a view, or "Place" puts the asset into the middle of the
view that was used last:

- `asset.place` makes the entity for it: a `func_static` for the file of a model, a
  `func_animate` that stands idle for a decl of the type `model`, a `func_emitter`
  for a particle.
- In the camera it touches what is behind the mouse, a floor, a wall or a ceiling,
  and lies on the grid along that. A model on the way is not in the way: only
  brushes and patches are. In a flat view it is as deep as what was selected last.
- The level has it already while it is dragged, so what is seen is what it will be.
  It is one step of undo, and escape takes it back.
- A door has the shape of its brushes. "Make it" makes one of the selected ones.
- A material that is dropped on a brush is for that one, or for the whole
  selection if the brush is in it.
- A key in the inspector that names an asset has a button when one is chosen that it
  can take.

What it shows:

- Entities and particles have no folders, but a word that three or more begin
  with is one: `monster_`.
- What lacks a file is hidden, and so is an entity without a class in the code of
  the game, like a kind of damage. "Unusable" shows them. Two thirds of the
  materials of the demo lack an image.
- Which ones these are is found out while the window goes on. The grid only grows
  at its end meanwhile, so nothing moves away from the mouse.
- `preview/` draws the pictures in the editor's own process, those in view first,
  for 6 ms of each frame. None is drawn while something in a view follows the
  mouse. The last 512 are kept, in 75 MB, and textures that only pictures need go
  when they are more than 256 MB.
- It shows the assets as they were when it was opened first. A file that is new
  since then needs a new start of the editor.

## Drawing a viewport

1. The engine draws its render world in a frame of its own, as large as the
   viewport, on the device of the toolkit.
2. Before the frame is over the editor draws into it, with its depth: grid,
   outlines, boxes of entities without a model, handles.
3. The frame is presented into a texture instead of a window, which the toolkit
   shows as an image.

A wireframe view has only step 2. A viewport is drawn again when the document,
its camera or the selection has changed, or time passes in it: "Animate" in the
view menu. An editor that nobody touches does nothing.

## Compile and run

`idEditorJobs`: `sk4 map compile` and `sk4 project run` in a process of their own,
with JSON as the answer. The window goes on, shows that something runs and puts the
problems into their panel. The compiler reads files, so the map is saved before.

## How fast

On the largest map of the demo (2551 entities, 11 000 brushes and patches), in a
view of 1920 x 1080, on the integrated GPU of the reference machine:

| | Goal | Measured |
| --- | --- | --- |
| From start to a picture | 5 s, as long as the game takes | 1.6 s |
| A frame while flying, evenly lit | 16 ms | 2 to 17 ms |
| A frame while flying, lit | 33 ms | 2 to 48 ms |
| From a move of the mouse to the picture while dragging a brush or a light | 33 ms | 25 to 33 ms |
| Describing the window | 1 ms | 0.02 ms |
| A frame while scrolling through all materials, with their pictures | 16 ms | 7 to 11 ms |

A frame takes as long as there is much to see: 2 ms in front of a wall, the most
when all of the level is in the view, because nothing is hidden behind anything.
Lit that is 21 000 draws, three quarters of the time on the CPU, one draw after
the other, and it misses the goal. `demo_mars_city1` is the same there, 42 ms, and
a drag in it takes 15 to 19 ms.

The asset browser makes neither flying nor a drag slower: below a camera and a
view from above, with pictures still to draw, both take what they take with
another panel there. A model that comes out of the browser into the largest level
takes 33 ms from the mouse to the picture, as a brush does.

`sktech4-editor --measure <map>` measures them.

## Tests

- `tests/editor`: geometry, picking, cameras, gestures, selection, without a GPU.
- Scripts of `idKitRobot` for the whole program: `sktech4-editor --script`, on
  `tests/editor/studio`, a project of our own, with the same commands as the
  gallery and `expect`.
- `web-editor`: the page in Chromium. `web-server`: the server alone, and what it
  has to refuse.
- Pictures only of our own content.

## Parts

1. The scene in viewports: textured, lit, wireframe. Cameras and the grid.
2. Selection, outliner, inspector.
3. Tools: move, rotate, scale, create, delete, duplicate, undo, save, what
   changed.
4. Problems, compile, run.
5. The asset browser.

Later, in this order unless something else is needed first: faces and textures of
a brush, points of a patch, clipper; sounds in the asset browser; a link to the
running game (3.1.4).

## In a page

`node web/edit.mjs <project>` on the machine that has the project, and a browser:
the same editor from the same code, compiled to WebAssembly.

```
 browser                                    web/edit.mjs, in Node
 +--------------------------------+         +---------------------------+
 | sktech4-editor.wasm            |  blocks | Host, Origin, token       |
 |   /data, /project: web/editor/ | <------ | the game: read            |
 |   files.js                     | ------> | the project: read, write  |
 |                                |  saves  |                           |
 | web/editor/session.js          | <------ | one page at a time, what  |
 |                                |  events | others change             |
 | web/editor/jobs.js             | <-----> | sk4 map compile           |
 |   play.html, in a frame: the   |  a job  |                           |
 |   engine of the web build      |         |                           |
 +--------------------------------+         +---------------------------+
```

- **What differs** is in files of its own: `editor/web/` has another `main`, the
  window is `sys/web/web_toolkit.cpp`. `main` ends before the device comes, which
  is why everything starts from a callback, and nothing waits.
- **Files.** `files.js` is a file system of Emscripten. The engine reads a pack
  here and there and can't wait, so a block of 256 KB is loaded when it is read,
  with a request that blocks the page (decision 130). What the last start has read
  is loaded before the start, all at once. The address of a block has the version
  of its file, so the browser keeps it for good and nothing is loaded twice.
- **Saving.** A file is written when it is closed or renamed, with the version that
  the page knows, and the page waits for the answer. If somebody else has written
  it meanwhile the server refuses, and the editor asks whose it should be, as in a
  window (decision 133). Within two seconds it hears of what others change.
- **After a crash** or a closed tab the copies in `.sk4/unsaved` are offered, by the
  next page or by the editor in a window: it is the same `idEditRecovery`. They are
  made every ten seconds and when the tab is hidden. A tab with changes asks before
  it closes.
- **One page at a time** has a project. The next one is told since when, and can take
  over: the first one can't save from then on (decision 134). If the server goes
  away the page says so and goes on when it is back.
- **Compile.** The server starts `sk4 map compile` and sends what it prints as it
  comes. The answer of the request is the job: if the page goes away or presses
  Stop, the compiler is killed. The check of a map is the same operation in the
  page itself, which sees what isn't saved.
- **Play** opens the engine of the web build in a frame over the editor, with the
  arguments that `sk4 project run` would give, and the blocks of files that the
  editor has already (decision 135). Its saves and settings stay in the browser.
  Esc frees the mouse and shows the way back to the editor.
- **Flying** and every other drag with the camera takes the mouse with the pointer
  lock of the browser, so it doesn't end at the screen: `idKitPlatform::HoldMouse`.
- **Keys** of the browser stay with it: its tabs, its tools, full screen, and
  Ctrl+R to reload. F5 plays, as in a window.

With `game/demo_mars_city1`, on the reference machine with the browser on it:

| | |
| --- | --- |
| The first start, 148 MB of the 461 MB of the demo | 5.6 s |
| The next ones, nothing is loaded | 3.7 s |
| The same in a window | 1.6 s |
| From F5 until one plays, 6 s of it is the level | 7 s |
| A frame while flying, at 1600x1000, median and 95 % | 16.6 ms, 18 ms |

### Who may use it

The server reads and writes files and starts programs, so (decision 132):

- It listens on 127.0.0.1. For another `--address`, or behind a proxy with
  `--origin`, it makes a token and prints it in the address to open. A cookie has
  it from then on.
- The host of a request has to be a name of the server, and its origin the page of
  the server. So neither another page in the same browser nor a name that points
  here can use it.
- It serves a file only if it has found it in the folders `base`, `d3xp` and `demo`
  of the game or in the content of the project. Nothing that begins with a dot, no
  key of the game, and no link that leads out: the server names those at the start.
- It writes only what the editor saves: `maps/**/*.map` of the content, and the
  copies of them in `.sk4/unsaved` with their `index.json`. The engine loads a
  library and runs `autoexec.cfg` from the same content, so a page that could write
  any file could start any program. What a path really is, after all links, has to
  be such a file as well.
- It starts `sk4` and nothing else, without a shell. A page chooses a line of a table,
  which is `map compile` so far, and a map, whose path has to begin with `maps/`.
- There is no encryption of its own. Browsers have WebGPU only for `https://` and
  for the machine itself, so from elsewhere it is a tunnel, `ssh -L
  8090:localhost:8090 <host>`, or a proxy with a certificate.

## Never

- A second copy of the level that has to be kept the same.
- A change that only the editor can make.
- The window of another toolkit, for a file dialog for one.
