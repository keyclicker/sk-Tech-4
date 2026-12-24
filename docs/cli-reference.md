# Reference of sk4

Made by `scripts/cli_reference.py` from the table of operations, don't edit it
by hand. What an operation is, and how input and output work, is in
[cli.md](cli.md).

## `project.create`

Make a project: a folder with a project.json and a folder for its content.
Changes files.

- `path` (path, required): the folder, which may exist already
- `--name` (string): the name of the project, that of the folder if there is
  none
- `--game` (`base` or `d3xp`, default `"base"`): the game that it builds on
- `--content` (string): the folder for the content, made from the name if there
  is none
- `--startMap` (string, default `""`): the map to begin with, like `game/a`

## `project.info`

Show the project.

## `project.run`

Play the project and wait until the game ends. It fails if the game reports an
error, too. Saves and configuration are in `.sk4/save` of the project.

- `arguments` (list of string, default `[]`): more arguments for the game, like
  `+wait 300 +quit`
- `--map` (string): the map to begin with, `startMap` of the project if there is
  none, the menu if it is empty
- `--headless` (boolean, default `false`): without a window, sound and input
- `--timeout` (number, default `0`): end the game after so many seconds, 0 is
  never

## `file.list`

List a folder of the game and the project, pk4 files included. Needs the files
of the engine.

- `folder` (string, default `""`): like `maps/game`, empty for the top
- `--extension` (string, default `""`): only files with this extension
- `--recursive` (boolean, default `false`): all files in the folders below, too

## `file.find`

Find files of the game and the project by name. Needs the files of the engine.

- `pattern` (string, required): `*` is any text, `?` any character. With a / in
  it, it is about the whole path, otherwise about the name

## `file.read`

Read a file as the engine sees it, and tell whether it is in a pk4 or loose.
Needs the files of the engine.

- `path` (string, required): like `maps/game/a.map`

## `file.write`

Write a text file of the project. One of the game is not touched, the project
gets a file that takes its place. Needs the files of the engine. Changes files.

- `path` (string, required): like `script/my_mod.script`
- `text` (string, required): all of the file, in characters of Latin-1

## `decl.types`

The types of decls, and the folder and extension of files that have them.

## `decl.list`

List decls of the game and the project. Needs the files of the engine.

- `pattern` (string, default `"*"`): for the whole name, `*` is any text and `?`
  any character
- `--type` (`table` or `material` or `skin` or `sound` or `entityDef` or
  `mapDef` or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or
  `video` or `audio` or `model`): `sk4 decl types` tells what they are
- `--from` (`all` or `project` or `game`, default `"all"`): files of the
  project, files of the game, or both

## `decl.show`

The text of a decl, and where it is. For an entityDef also its keys, each with
the entityDef that it comes from. Needs the files of the engine.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`

## `decl.check`

Parse decls as the engine does and tell what it doesn't like: one, those of a
file, or all of the project. Of a `model` only the braces are checked. Needs the
decls of the engine.

- `--type` (`table` or `material` or `skin` or `sound` or `entityDef` or
  `mapDef` or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or
  `video` or `audio` or `model`): `sk4 decl types` tells what they are
- `--name` (string): of one decl, with its `type`
- `--file` (string): like `materials/my_mod.mtr`

## `class.show`

What can be set on an entity of a class: the keys of its entityDef and of those
it inherits from, with their types and help. A key that nobody has described has
no type. Needs the files of the engine.

- `name` (string, required): the classname, like `light`

## `engine.info`

The version of the engine, and which game data and project are in use.

## Error codes

| Code | Exit code | Meaning |
| --- | --- | --- |
| `bad-json` | 2 | the input is not JSON |
| `unknown-operation` | 2 | there is no operation of this name |
| `invalid-parameter` | 2 | a parameter is missing, unknown or has a wrong value |
| `not-found` | 1 | what the operation works on is not there |
| `already-exists` | 1 | what the operation makes is there already |
| `ambiguous` | 1 | the name belongs to more than one |
| `invalid-file` | 1 | the content of a file is damaged |
| `file-error` | 1 | the system can't read or write a file |
| `no-data` | 1 | the operation needs game data, and nobody said where it is |
| `no-project` | 1 | the operation needs a project, and there is none |
| `not-supported` | 1 | this build can't do it |
| `game-failed` | 1 | the game ended with an error |
| `timeout` | 1 | it took longer than it may |
| `changed-on-disk` | 1 | somebody else wrote the file since it was read |
| `nothing-to-undo` | 1 | there is no step to undo or redo |
| `step-blocked` | 1 | a step can't be undone or redone before another one |
| `batch-failed` | 1 | a line of an atomic batch failed, so nothing was written |
| `engine-error` | 3 | the engine gave up on the operation, others may work |
| `engine-broken` | 3 | the engine crashed or can't go on, sk4 ends |
