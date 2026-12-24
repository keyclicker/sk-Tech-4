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

- `edit/`: the editing API, a library of the engine. No window, no renderer
  calls, no terminal, no global selection. It may use `idlib`, `framework`,
  `cm` and `tools`. The engine and the game don't know it, and build without.
- `cli/`: the executable `sk4`. Turns arguments into operations and results
  into text. No logic that the editor would miss.
- `sk4` boots the engine without video and sound, like `sktech4-headless`. That
  takes half a second. An operation says what it needs, files, decls or a
  running game, and no more than that is started.

## Operations

`idEditOperation`: a name like `entity.set`, a sentence of help, typed
parameters, what it needs, whether it changes something, and a function from
JSON to a result or an error. They are in one table.

- The command line comes from the table: `entity.set` is `sk4 entity set`. So
  do `--help` and `sk4 describe`, which prints all operations as JSON Schema.
- An operation reads and changes documents, never a file behind their back.
- What it works on is a parameter. A selection is a query or a list of names,
  passed in.
- An entity is named by its `name`. A brush is an index in its entity, valid
  until the next change of that entity.

## Input and output

- `sk4 <noun> <verb> [arguments] [--option value]`. `--json '{...}'` or
  `--json -` gives all the parameters at once.
- The result goes to stdout, what the engine prints to stderr. On a terminal
  it is text, in a pipe or with `--output json` one JSON object:

  ```json
  { "ok": true, "result": { } , "warnings": [] }
  { "ok": false, "error": { "code": "not-found", "message": "...",
    "file": "maps/a.map", "line": 12, "hint": "..." } }
  ```

- A code of an error is stable, its message is not. Warnings of the engine
  that belong to the operation are in `warnings`, with file and line.
- Exit codes: 0 done, 1 the operation failed, 2 it was called wrong, 3 the
  engine broke.
- `sk4 batch` reads operations from stdin, one JSON object per line, and
  answers with one line each. Documents stay open between them, `--atomic`
  saves all or nothing. It is how a program should do many things.
- `--dry-run` for everything that changes something: the answer and the diff,
  and no file is written.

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
- Saving fails if the file has changed on disk since it was read. A file in a
  pk4 is read-only, a change makes a loose copy in the project.

## Projects

A project is a folder with `project.json`: the name, the game it builds on
(`base`, `d3xp`), the folder of its content, where maps start. Game data is
not in it: the path comes from `--data`, `SKTECH4_DATA`, or a file in the
user's configuration, and is never written into the project.

## Steps

1. `edit/` and `sk4`: JSON, the table of operations, output, `describe`,
   `batch`, projects, `run`.
2. The map document and its history, `map`, `entity`, `brush` and `patch`.
3. Assets: decls, references, images, sounds, the compilers.
4. The running game: state, input, pictures, tests of a game.

Each step has an example in `docs/`, and its tests run on `tests/data`.
