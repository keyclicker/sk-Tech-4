# The CLI and the editing API

How plan item 3.1 is built. Background: [editor-research.md](editor-research.md),
decisions 45-48.

An operation is written once. The CLI, the editor, a script and an agent are
four ways to call it.

```
 sk4 (CLI)     editor (3.3)     web server (3.4)
      \             |             /
       operations, by name, JSON in and out        edit/
       documents, history, checks                  edit/
       files, decls, compilers, live game          engine
```

## Modules

- `edit/`: the editing API, a library of the engine. No window, no drawing, no
  terminal, no global selection. It may use `idlib`, `framework`,
  `cm` and `tools`. The engine and the game don't know it, and build without.
- `preview/`: draws assets, for a program with a GPU. `sktech4-preview` does it
  for `sk4`.
- `cli/`: the executable `sk4`. Turns arguments into operations and results
  into text. No logic that the editor would miss.
- `sk4` starts only the parts of the engine that an operation says it needs:
  nothing (5 ms), files (10 ms with the demo) or decls. It has an `idCommon` of
  its own for that (decision 52). The game always runs in another process
  (decision 90).

## Operations

`idEditOperation`: a name like `entity.set`, a sentence of help, typed
parameters, what it needs, whether it changes something, and a function from
JSON to a result or an error. They are in one table.

- The command line comes from the table: `entity.set` is `sk4 entity set`. So
  do `--help` and `sk4 describe`, which prints all operations as JSON Schema.
- A parameter is a string, a path, a number, a bool, any of these, a vector, one
  of a few names, a list, or keys with values: an object of strings in JSON,
  `key=value` words on a command line. The table says which are required, what
  the others are by default, and which need no name on a command line. The check
  comes from the table: a function gets only valid parameters.
- An operation reads and changes documents, never a file behind their back. The
  session has them (`idEditDocuments`) and saves them. The few that write files
  by themselves, `project.create` and compilers, say so in the table.
- What it works on is a parameter. A selection is a query or a list of names,
  passed in.
- An entity is addressed by its `name` if that is unique, else as `#<number>`,
  its place in the file from 0, the world. Real maps have entities without a
  name, lights for one, and names used twice: a name that several have is the
  error `ambiguous`, with their numbers. An answer uses the same addresses.
- A number is valid until an entity is added or removed. A program that keeps
  the document open, as the editor does, remembers the id of an entity
  (`idEditMap::IdOf`). It survives every change, undo and redo, and is never in
  a file.
- A brush is an index in its entity, valid until one of the entity is deleted.
  Patches are numbered with them, so `brush.move` and others work on both.
- A side of a brush is an index in it, valid until the shape of the brush
  changes. `texture.*` works on sides and patches, with right and up as one sees
  a side from outside.
- A corner of a brush and a control point of a patch are named by their place,
  not by a number: brushes that touch have one in common, and `brush.reshape`
  moves it for all of them. An edge is two places. What would leave a brush with
  a dent, or with nothing in it, is refused, never repaired.
- Places and directions are in the world, in parameters and in results, whatever
  the origin of the entity is. Only in the file brushes are relative to it.
- A map is `game/a` or `maps/game/a.map`.
- A search that can find thousands gives the first 100: `total` counts them all,
  `limit` asks for more, 0 for all.

## Input and output

- `sk4 <noun> <verb> [arguments] [--option value]`. `--json '{...}'` or
  `--json -` gives all the parameters at once.
- The result goes to stdout. On a terminal it is text, with warnings on stderr,
  in a pipe or with `--output json` one JSON object. What the engine or a game
  prints on the way is not shown, `--verbose` sends it to stderr:

  ```json
  { "ok": true, "result": { } , "warnings": [] }
  { "ok": false, "error": { "code": "not-found", "message": "...",
    "file": "maps/a.map", "line": 12, "hint": "...", "details": { } },
    "warnings": [] }
  ```

- A code of an error is stable, its message is not. `details` is for programs,
  like the exit code of a game. Warnings of the engine that belong to the
  operation are in `warnings`, with file and line.
- Exit codes: 0 done, 1 the operation failed, 2 it was called wrong, 3 the
  engine broke. A crash answers with JSON and 3 as well.
- `sk4 batch` reads operations from stdin, one JSON object per line, and
  answers with one line each, always in JSON:

  ```json
  { "operation": "file.read", "parameters": { "path": "default.cfg" } }
  ```

  A line that is wrong or fails doesn't stop the others, and the exit code is 1
  then. Only `engine-broken` ends a batch. Documents stay open between the
  lines. It is how a program should do many things.
- With `--atomic` a batch writes at its end, if no line has failed. Lines see
  what those before them have changed. One more answer at the end has the files,
  or the error `batch-failed`.
- What an operation has written is in `files` of its result, by the path in the
  game and of the OS.
- `--dry-run` for everything that changes something: the answer with a diff for
  each file, and no file is written. A batch goes on from the changes that were
  not written. On a terminal it is only the diff, which `git apply` takes.

## Documents

- A document is a file with its bytes. What did not change keeps them:
  comments, order, spelling of numbers, line ends.
- `idEditMap` is a new class, for the `.map`. `idMapFile` stays as it is for the
  compilers and the game (question 1 of the study). Both read the same files,
  a test holds them together.
- A file with decls is a list of decls and the text between them. A change
  replaces the text of a key or of a decl.
- Every operation makes one step of the history, by itself, with an author. A
  step can cover several documents: a rename in ten files is undone at once.
- Every kind of document is an `idEditDocument`, and `EditDocument_ForPath` knows
  which class fits to a path. If an operation fails, or one of its files can't
  be written, all of them are as they were.
- Saving fails if the file has changed on disk since it was read. A file in a
  pk4 is read-only, a change makes a loose copy in the project.

## Decls

- `idEditDecls` is an index of the text of all decls, with their places:
  12000 of the demo in 60 ms. Listing, showing and changing decls works on it,
  so it needs no parsers, no media and no game (decision 57).
- `idEditDeclFile` finds decls as the engine does, with its lexer. It opens
  damaged files too, how else could they be repaired.
- The first decl of a name counts, in the order in which the engine reads
  folders and files. `decl.check` tells of those that it hides.
- `decl.check` runs the parsers of the engine, on text that isn't saved, too.
  A damaged decl is a result, `"valid": false`, not an error. The parser of
  `model` is in the game: of these only the braces are checked. What a decl
  uses and nobody has made is in `missing`. The engine draws black for it and
  goes on, so it is no mistake: shipped decls miss things, too.
- `decl.set` changes keys of an `entityDef`, or the text of any decl. What it
  gets has to be this one decl, with its braces closed, whatever else is wrong
  with it: `decl.check` tells that.
- `asset.references` knows from the parsers of the engine and the game which
  word is followed by the name of what (`EditAssets.cpp`). A string that is the
  name but could be anything is in `maybe`, and `limits` says what can't be
  found. `decl.rename` changes the first kind and never the second
  (decision 58).
- `class.show` is an `entityDef` for whoever sets keys of an entity: `editor_*`
  keys are the help and the types of others. The keys of a light that only the
  engine knows are `from` the `engine`.

## Images, models, sounds and compilers

- `image.info` and `sound.info` read only the headers of files, so they need
  neither a GPU nor a sound device. All files that the engine could take are in
  the answer, and a `problem` for one that it can't use.
- `model.info` loads the model as the engine does, without drawing it. It takes
  the name of a `model` decl, too.
- `map.compile` runs `dmap` and the AAS compiler in a process of its own, as
  `project.run` does (decision 59). What it writes goes into the project, also
  for a map in a pk4.
- `map.check` warns with `missing-asset` of images, models and sounds that a map
  or its materials use and that aren't there.
- `problems` of `map.compile` have the entity, the brush and the line in the
  map. A leak is the error `map-leaks`: `details` has the points from the
  outside to an entity, and no `.lin` file stays behind.
- The compilers read the file on disk. A map with changes that aren't saved
  isn't compiled, so it can't be in an atomic batch.

## Assets in a map

`asset.place` puts one there without knowing which entity shows it:

```sh
sk4 asset place game/room model models/mapobjects/crate.lwo --origin "0 0 64"
sk4 asset place game/room particle smoke --origin "0 0 64"
```

The file of a model gets a `func_static`, a decl of the type `model` a
`func_animate` with its first pose, a particle a `func_emitter`, and an `entityDef`
is one already. One that has the shape of its brushes is refused, the hint says
what to do instead.

## Pictures of assets

`asset.picture` draws one asset, `asset.sheet` everything that a pattern finds,
with names and sizes below. Whoever builds a level chooses by them:

```sh
sk4 asset sheet material "textures/base_floor/*"
sk4 asset sheet model "models/mapobjects/lights/*"
sk4 asset picture model monster_demon_imp --animation walk --time 0.4
```

- A material is on a flat square, as large as the texture is on a new brush, and
  its size in units is in the answer. There is even light, and a lamp close by
  that shows bumps and what shines. A checker is behind what one can look
  through. A light is shown by what it throws on a white floor, a material that
  the game doesn't draw by its image for editors, as `"look": "hidden"`.
- Models and entities are seen from the side that shows most of them. An entity
  without a model is a box in the color of its class. With `animation` a figure
  takes a pose, otherwise it stands as it was made.
- What moves is shown at a moment at which there is something to see, a strobe
  when it is bright. `time` is for another one.
- Every asset has the same light, so a dark one is dark beside others.
- A sheet leaves out what lacks an image or a mesh, as most of the materials in
  the demo do. `skipped` counts them. What the engine can't use is `broken`, and
  the warnings say why. `next` is the `offset` of the next page.
- `sktech4-preview` draws. It is a process of its own with the engine and a GPU,
  asked over a private channel (decision 121). It ends with the session, so in a
  `sk4 batch` only the first picture waits for its start. Without a GPU the error
  is `no-gpu`, after a crash of the driver `preview-failed` with the log.
- Pictures stay in `.sk4/previews` of the project, under a name that is made of
  all that is in them (decision 122). Without a project there has to be a `path`.
- It reads files, so a batch with changes that aren't saved has no pictures.

| With the demo, on a Radeon 890M | |
| --- | --- |
| One picture | 0.6-1 s |
| The next one of a batch | 0.04 s |
| A sheet with 48 | 0.7-1.5 s |
| One that is there already | 0.1 s |
| Such a sheet | 0.1-0.4 s |

`idPreview` knows neither the process nor `sk4`: the editor can draw with it on
its own device, for the asset browser.

## Example: a level from nothing

A room, with a light and a place to start in, on the data of the demo:

```sh
sk4 project create ~/my_mod --startMap room && cd ~/my_mod
sk4 map create room
wall=textures/base_wall/lfwall4
sk4 brush create room $wall --min "-256 -256 -16" --max "256 256 0"
sk4 brush create room $wall --min "-256 -256 192" --max "256 256 208"
sk4 brush create room $wall --min "-272 -256 0" --max "-256 256 192"
sk4 brush create room $wall --min "256 -256 0" --max "272 256 192"
sk4 brush create room $wall --min "-256 -272 0" --max "256 -256 192"
sk4 brush create room $wall --min "-256 256 0" --max "256 272 192"
sk4 entity create room light "origin=0 0 128" "light_radius=400 400 400"
sk4 entity create room info_player_start "origin=-128 0 8" angle=0
sk4 map check room
sk4 map compile room
sk4 project run
```

## Projects

A project is a folder with `project.json`: the name, the game it builds on
(`base`, `d3xp`), the folder of its content, where maps start. Game data is
not in it: the path comes from `--data`, `SKTECH4_DATA`, or `"data"` in
`~/.config/sktech4/sk4.json`, and is never written into the project.

```json
{ "name": "My Mod", "game": "base", "content": "my_mod", "startMap": "game/a" }
```

- The project is the one that the current folder is in, or `--project`.
- The folder of the content is what the engine calls `fs_game`, in the project
  as its `fs_devpath`. `sk4` leaves `fs_savepath` of the user out: what lies
  around there is not the project.
- A project for `base` plays on the demo if there is only that.
- `project.run` keeps saves and configuration in `.sk4/save` of the project,
  which `project.create` tells Git to ignore. Those of the user are neither read
  nor written.
- `project.run` fails if the game reports an error or doesn't find the map,
  though the game exits with 0 then.

## The running game

`game.start` starts the engine as a player's does, and the lines of the batch
after it play:

```
 sk4                                   the engine, with com_remote
   game.wait ──► idEditSession           idCommonLocal::Frame
                      │                       │
                 idEditLiveGame ──socket──► idRemoteControl ──► idGameEdit
                 a process, its log,         tics, input,        entities,
                 a time limit                commands, pictures  events
```

- The channel is one end of a `socketpair` that the engine inherits. It has no
  name and no port, so nobody else can reach it (decision 91). `com_remote` can
  only be set on the command line, and without it nothing is different.
- A line is a request or its answer, in JSON, like those of a batch:

  ```json
  { "operation": "game.step", "parameters": { "tics": 60 } }
  { "ok": true, "result": { "map": "level", "tic": 85 }, "warnings": [] }
  ```

- The game stands still between requests. A step is a number of tics, 60 are a
  second, and no clock has a part in it: the same lines give the same state and
  the same pictures (decision 92). A test holds that, three runs and drawing or
  not.
- `game.input` is what the player holds until the next one: movement, buttons
  and the direction of the view. It goes into the user commands beside keyboard
  and mouse, so the player moves by his own physics. `at` looks at an entity, at
  its screen if it has one, and `toward` at a place.
- `game.get` shows an entity in JSON. `dumpState`, which `game_state.py` uses,
  prints the same JSON as text, without `screens`. `game.picture` is the `screenshot` of the
  console, which `screenshots.py` uses.
- `game.check` and `game.wait` take a condition on a property, a path into the
  JSON of `game.get`: `door.state` equals `open`. `sk4` looks after every tic,
  the engine knows nothing of conditions.
- With `draw` the engine is `sktech4` on SDL's offscreen driver: a GPU, no
  window, no sound. No GPU is the error `no-gpu`. Without `draw` it is
  `sktech4-headless`, which needs none.
- What the engine warns about is in the answer, and an error is the answer:
  `game-failed`. After an error that drops to the menu the game still runs. A
  crash has the signal and the stack in `details`. A game that doesn't answer
  within `timeout` seconds is made to crash, so that it tells where it hangs.
  `sk4` goes on after all of these.
- Each game begins with an empty folder for its saves, in `.sk4/games` of the
  project. Its log stays there until the next game.
- One game runs at a time, and it ends with the batch.

### Tests

A test is what one would type into a batch, with a name in front
(decision 93). They are in `tests/*.jsonl` of the project, `sk4 test run` plays
them, each in a game of its own:

```json
// the only way out
{ "test": "the door opens", "map": "level" }
{ "operation": "game.input", "parameters": { "forward": 1 } }
{ "operation": "game.wait", "parameters": { "entity": "door",
  "property": "door.state", "equals": "open", "tics": 300 } }
```

(One object on each line.) The first line holds what `game.start` takes.
Operations and parameters are checked before the first game starts, and those
that change files are refused. The first line that fails ends its test, not
the others. The exit code is 1 then, and `.sk4/tests` has a folder with the log,
the state of all entities and a picture. If the test draws nothing, it is
played again with a renderer for the picture.

### Later

- The preview of the editor (decision 48) is another caller of the same
  requests, on the same channel.
- In the page nothing of it runs so far. `idRemoteControl` doesn't know where its
  lines come from, so `idSysChannel` for the web is what is missing. In a page
  that is a function that JavaScript calls, and the engine answers in its next
  frame. In Node it is a pipe. `WaitForFrame` must not block there, but return
  to the browser. Tests of a project would need `sk4` or its session in the page
  too, which belongs to 3.4.

## Steps

1. `edit/` and `sk4`: JSON, the table of operations, output, `describe`,
   `batch`, projects, `run`.
2. The map document and its history, `map`, `entity`, `brush` and `patch`.
3. Assets: decls, references, images, sounds, the compilers.
4. The running game: state, input, pictures, tests of a game.

Each step has an example in `docs/`, and its tests run on `tests/data`. All
operations are in [cli-reference.md](cli-reference.md), made from the table by
`scripts/cli_reference.py`.
