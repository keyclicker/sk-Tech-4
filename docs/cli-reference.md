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
- `--limit` (integer, default `100`): no more results than this, 0 for all.
  `total` counts them all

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
- `--limit` (integer, default `100`): no more results than this, 0 for all.
  `total` counts them all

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

## `decl.create`

Add a decl to a file of the project. Needs the files of the engine. Changes
files.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`
- `text` (string, required): the braces and what is in them, or all of the decl
- `--file` (string, default `""`): like `materials/my_mod.mtr`, which is what it
  is without it. A new file is made

## `decl.set`

Set keys of an entityDef, new ones or those it has, or change the text of any
decl. Needs the files of the engine. Changes files.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`
- `keys` (`key=value`): keys of an entityDef or a mapDef and their values, like
  `mass=50 "size=8 8 8"`
- `--text` (string): the braces and what is in them, or all of the decl as
  `decl.show` has it

## `decl.unset`

Remove keys of an entityDef, so that those it inherits count. Needs the files of
the engine. Changes files.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`
- `keys` (list of string, required): the names of the keys

## `decl.rename`

Rename a decl and what refers to it. Names that may refer to it stay and are in
`maybe`, `usedBy` has what can't be changed, like models. Needs the files of the
engine. Changes files.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`
- `newName` (string, required): there must be no decl with it

## `decl.delete`

Delete a decl, and tell what still refers to it. Needs the files of the engine.
Changes files.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model`, required): `sk4 decl types` tells what they are
- `name` (string, required): like `textures/base_wall/lfwall13f3`

## `class.show`

What can be set on an entity of a class: the keys of its entityDef and of those
it inherits from, with their types and help. A key that nobody has described has
no type. `from` is `engine` for one that only the engine knows. Needs the files
of the engine.

- `name` (string, required): the classname, like `light`

## `asset.references`

What refers to a decl, an image, a model, a sound or another file, and what it
uses itself. Maps, decls, GUIs, scripts and models are searched, `limits` says
what can't be found there. Needs the files of the engine.

- `type` (`table` or `material` or `skin` or `sound` or `entityDef` or `mapDef`
  or `fx` or `particle` or `articulatedFigure` or `pda` or `email` or `video` or
  `audio` or `model` or `image` or `file`, required): the type of a decl,
  `image`, or `file` for models, sounds, GUIs and maps
- `name` (string, required): of the decl, or the path of the file

## `asset.picture`

Draw an asset into a PNG, and tell its size in units, its triangles, what kind
of surface it is. A material is on a flat square under a lamp, with a checker
behind if one can look through; a light is what it throws on a white floor. This
needs a GPU, but no window. Needs the files of the engine.

- `type` (`material` or `model` or `entityDef` or `particle`, required): what it
  is. A `model` is a decl or a file
- `name` (string, required): of the decl, or the path of a model
- `--path` (path): the PNG to write, in `.sk4/previews` of the project if there
  is none
- `--size` (integer, default `512`): of the picture in pixels, it is square
- `--skin` (string): a skin for a model
- `--animation` (string): let a model take a pose of this animation: a name that
  its decl has, or an .md5anim
- `--time` (number): seconds since it began, for an animation, a particle and
  materials that move. Without it there is something to see

## `asset.sheet`

Draw all assets that a pattern finds into one PNG, with their names and sizes,
to choose by the look. Those that lack an image or a mesh are left out,
`skipped` counts them. Needs the files of the engine.

- `type` (`material` or `model` or `entityDef` or `particle`, required): what it
  is. A `model` is a decl or a file
- `pattern` (string, default `"*"`): for the whole name, `*` is any text and `?`
  any character
- `--path` (path): the PNG to write, in `.sk4/previews` of the project if there
  is none
- `--limit` (integer, default `48`): no more pictures than this. If there are
  more assets, `next` is the `offset` for the rest
- `--offset` (integer, default `0`): how many assets to leave out at the
  beginning
- `--columns` (integer, default `8`): how many are in a row
- `--size` (integer, default `192`): of each picture, in pixels

## `asset.place`

Put an asset into a map: an entity of a class, or one that shows a model or a
particle. The file of a model gets a `func_static`, a decl of the type `model` a
`func_animate` that stands idle, a particle a `func_emitter`. Needs the files of
the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `type` (`model` or `entityDef` or `particle`, required): what it is
- `name` (string, required): of the decl, or the path of a model
- `--origin` (vector, required): where it is

## `image.info`

The files of an image, their format and size. The engine takes the first that it
can use: the compressed one in `dds/` if the source isn't newer, but not for
bump maps and lights, then the .tga, then the .jpg. A cube has a file for each
side. Needs the files of the engine.

- `name` (string, required): as a material names it, like
  `textures/base_wall/lfwall13f3`

## `model.info`

The surfaces of a model with their materials, its bounds, and the joints if it
is animated. The numbers are those of the engine, which merges vertices and
doubles a surface that is seen from both sides. Needs the decls of the engine.

- `name` (string, required): a file like `models/a.lwo`, or a decl of the type
  `model`

## `sound.info`

The files of a sound, their format and length. An .ogg takes the place of a .wav
with the same name. Needs the files of the engine.

- `name` (string, required): a decl of the type `sound`, or a file like
  `sound/a.wav`

## `map.create`

Make a map with nothing in it but the world, the entity #0. Needs the files of
the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`

## `map.info`

Count what is in a map: entities by class, brushes and patches, those that use a
material. `bounds` is where they are. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`

## `map.check`

Look for mistakes in a map. An error is what the compiler or the game can't cope
with, a warning can be meant so: a key that names a missing entity is one, and
maps that shipped have dozens. Finding some is no failure. Leaks are for the
compiler to find. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`

## `map.compile`

Compile a map for the game: the surfaces and shadows of the level (.proc), what
things collide with (.cm, unless the one that is there fits), and where monsters
can walk (.aas*). All of it goes into the project, for a map of the game as
well. A leak is the error `map-leaks`, with the way through the hole. A dry run
doesn't know the files for monsters. Needs the files of the engine. Changes
files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `--noAAS` (boolean, default `false`): nothing for monsters
- `--noFlood` (boolean, default `false`): compile it with a leak, and with all
  that is outside
- `--timeout` (number, default `0`): give up after so many seconds, 0 is never

## `entity.find`

List entities of a map, those that everything given fits to. `brushes` counts
patches as well. In a pattern `*` is any text and `?` any character. Needs the
files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `--class` (string): a pattern, like `light*`
- `--name` (string): a pattern
- `--key` (string): a key that they have, like `target0`. The answer has its
  `value`
- `--value` (string): a pattern for the value of `key`, or of any key if there
  is none
- `--min` (vector): the lowest corner of a box that they touch, in the world
- `--max` (vector): the highest corner of the box
- `--limit` (integer, default `100`): no more results than this, 0 for all.
  `total` counts them all

## `entity.get`

Show an entity: its keys, where its brushes and patches are, which entities it
names and which ones name it. `bounds` is only its origin if it has no brushes,
the size of a model is not known. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes

## `entity.create`

Add an entity to a map. Without a `name` it gets a free one, which is in the
result. For a door or another entity with a shape, make its brushes with
`brush.create --entity`. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `class` (string, required): the name of an entityDef, like `light`. `sk4 class
  show` has the keys of one
- `keys` (`key=value`, default `{}`): keys and their values, like `"origin=0 0
  64" target=door_1`

## `entity.set`

Set keys of an entity, new ones or those it has. `name` does what
`entity.rename` does. `origin` moves an entity, but leaves its brushes where
they are: `entity.move` takes them along. Needs the files of the engine. Changes
files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `keys` (`key=value`, required): keys and their values, like `"origin=0 0 64"
  target=door_1`

## `entity.unset`

Remove keys of an entity, so that those of its class count. Its brushes stay
where they are if `origin` goes. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `keys` (list of string, required): the names of the keys

## `entity.rename`

Rename an entity, and the keys of others that name it. `references` counts
those. `kept` has keys with the old name that may mean something else, look at
them. Scripts are not changed: search them for the old name. Needs the files of
the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `name` (string, required): the new name, which no other entity has

## `entity.delete`

Delete entities with their brushes. `deadTargets` has the keys that still name
them. The numbers of entities behind them change. Needs the files of the engine.
Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entities` (list of string, required): their names, or `#<number>` in quotes
  as results have it for those without a name of their own

## `entity.duplicate`

Copy entities with their brushes. Copies get free names, and those that name
each other do so among the copies. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entities` (list of string, required): their names, or `#<number>` in quotes
  as results have it for those without a name of their own
- `--by` (vector, required): how far, in the world
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `entity.move`

Move entities with their brushes, curves and centers of light. Needs the files
of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entities` (list of string, required): their names, or `#<number>` in quotes
  as results have it for those without a name of their own
- `--by` (vector, required): how far, in the world
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `entity.rotate`

Turn entities with their brushes, one without brushes by its `angle` or
`rotation`. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entities` (list of string, required): their names, or `#<number>` in quotes
  as results have it for those without a name of their own
- `--degrees` (number, required): counterclockwise if the axis points at you, so
  about the default axis it turns from x to y
- `--axis` (vector, default `[0, 0, 1]`): a direction in the world
- `--about` (vector): the point in the world that stays where it is, the middle
  of them all if there is none
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `entity.scale`

Scale or mirror entities with their brushes. One without brushes only gets
another place: a light keeps its radius and a model its size. Needs the files of
the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entities` (list of string, required): their names, or `#<number>` in quotes
  as results have it for those without a name of their own
- `--factors` (vector, required): one for each axis of the world. -1 mirrors, 0
  is an error
- `--about` (vector): the point in the world that stays where it is, the middle
  of them all if there is none
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `brush.find`

List brushes and patches of a map, those that everything given fits to. `brush`
is the number in the entity, which holds until one of the entity is deleted.
`bounds` is in the world. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `--entity` (string): only those of this entity, `#0` is the world
- `--material` (string): a pattern for the material of a side, `*` is any text
  and `?` any character
- `--min` (vector): the lowest corner of a box that they touch, in the world
- `--max` (vector): the highest corner of the box
- `--limit` (integer, default `100`): no more results than this, 0 for all.
  `total` counts them all

## `brush.get`

Show a brush with its sides. `normal`, `distance` and `points`, the corners of a
side, are in the world. `texture` is the matrix that `brush.set` takes, and
`layout` says the same as `texture.set` does. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brush` (integer, required): its number in the entity, from 0

## `brush.create`

Add a brush: a box from `min` to `max`, or any convex shape by its corners.
Places are in the world, whatever entity it is for. The world has to be closed
for a level to compile: walls of a room touch or overlap. Needs the files of the
engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `material` (string, required): for all sides, like `textures/common/caulk`
- `--min` (vector): the lowest corner of the box
- `--max` (vector): the highest corner of the box
- `--points` (list of vector): the corners instead of a box, 4 to 64 in any
  order. On a command line one `--points "x y z"` for each
- `--texture` (list of vector): the matrix from places on a side to the texture,
  two rows of three numbers: a scale and a shear, and a shift. `"0.015625 0 0"
  "0 0.015625 0"` repeats it every 64 units. Without it a new brush has two
  texels of the image in a unit, as id's maps do. An option for each row on a
  command line
- `--entity` (string, default `"#0"`): the entity that it is for, the world if
  there is none

## `brush.set`

Change the material or the texture of brushes, and the material of patches.
Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--material` (string): the new one
- `--texture` (list of vector): the matrix from places on a side to the texture,
  two rows of three numbers: a scale and a shear, and a shift. `"0.015625 0 0"
  "0 0.015625 0"` repeats it every 64 units. Without it a new brush has two
  texels of the image in a unit, as id's maps do. An option for each row on a
  command line
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none

## `brush.reshape`

Move sides or corners of brushes, and control points of patches. A side goes
along its normal and the others grow and shrink with it. A corner takes the
edges along, and corners that come together become one. What would break a brush
is refused. The sides of a brush get new numbers if a corner makes others of
them. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--points` (list of vector): instead of sides the places of corners and
  control points, as `brush.get` and `patch.get` show them. All that are there
  move: two for an edge
- `--by` (vector, required): how far, in the world

## `brush.clip`

Cut brushes in two along a plane. Those that it misses stay as they are.
`brushes` are the parts: the one behind the plane has the old number, the one in
front of it a new one. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--normal` (vector, required): where the plane looks, in the world
- `--through` (vector, required): a point of the plane
- `--keep` (`both` or `behind` or `front`, default `"both"`): the parts that
  stay
- `--material` (string): for the sides where it was cut. They go on with the
  side that looks most into their direction if there is none

## `brush.assign`

Give brushes and patches to another entity. They stay where they are in the
world, and get new numbers. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--to` (string, required): the entity that gets them, `#0` for the world

## `brush.delete`

Delete brushes and patches of an entity. Those behind them get new numbers.
`left` is how many it still has. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well

## `brush.duplicate`

Copy brushes and patches of an entity. The copies come behind the others. Needs
the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--by` (vector, required): how far, in the world
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `brush.move`

Move brushes and patches of an entity. Needs the files of the engine. Changes
files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--by` (vector, required): how far, in the world
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `brush.rotate`

Turn brushes and patches of an entity. Needs the files of the engine. Changes
files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--degrees` (number, required): counterclockwise if the axis points at you, so
  about the default axis it turns from x to y
- `--axis` (vector, default `[0, 0, 1]`): a direction in the world
- `--about` (vector): the point in the world that stays where it is, the middle
  of them all if there is none
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `brush.scale`

Scale or mirror brushes and patches of an entity. Needs the files of the engine.
Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--factors` (vector, required): one for each axis of the world. -1 mirrors, 0
  is an error
- `--about` (vector): the point in the world that stays where it is, the middle
  of them all if there is none
- `--lockTextures` (boolean, default `true`): textures of brushes go with them,
  or with false they stay where they are in the world. Brushes in the format of
  Quake can't lock them

## `patch.get`

Show a patch, a curved surface, as `patch.create` takes it. `points` are in the
world. Needs the files of the engine.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `patch` (integer, required): its number in the entity, from 0. Brushes count
  as well

## `patch.create`

Add a patch, a curved surface: one of the usual shapes in a box, or any by its
points. It is seen from one side: if columns go to the right and rows go up,
from where you look at it. A patch doesn't close the world, it needs a brush
behind it. `brush.find`, `brush.set`, `brush.move`, `brush.reshape` and others
of `brush` work on patches, too. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `material` (string, required): like `textures/common/caulk`
- `--shape` (`flat` or `bevel` or `endcap` or `cylinder`): what fills the box
  from `min` to `max`. A bevel is a quarter of a tube, an endcap half of one
  with legs
- `--min` (vector): the lowest corner of the box
- `--max` (vector): the highest corner of the box
- `--axis` (`x` or `y` or `z`, default `"z"`): along the tube, or where a flat
  one looks. That lies on the lower side of the box
- `--turn` (integer, default `0`): degrees around the axis, counterclockwise if
  it points at you: 0, 90, 180 or 270
- `--inside` (boolean, default `false`): the shape is seen from inside, as an
  arch is
- `--columns` (integer): instead of a shape, how many columns of points it has.
  Columns and rows are odd numbers from 3
- `--points` (list of vector): all points in the world, column by column. The
  curve goes through every other one, those between pull it. On a command line
  one `--points "x y z"` for each
- `--texture` (list of number): texture coordinates, two numbers for each point.
  Without them the texture follows the length of the surface, as large as on a
  new brush
- `--horizontalSubdivisions` (integer, default `0`): how finely it is divided, 0
  leaves it to the engine
- `--verticalSubdivisions` (integer, default `0`): how finely it is divided, 0
  leaves it to the engine
- `--entity` (string, default `"#0"`): the entity that it is for, the world if
  there is none

## `patch.cap`

Close both ends of patches that are tubes, with new patches that look out of
them. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `patches` (list of integer, required): their numbers in the entity, from 0.
  Brushes count as well
- `--corners` (boolean, default `false`): fill what is between the curve and the
  corners of its box instead, as beside an arch
- `--material` (string): for the new ones, that of the patch if there is none

## `patch.flip`

Let patches be seen from the other side. Needs the files of the engine. Changes
files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `patches` (list of integer, required): their numbers in the entity, from 0.
  Brushes count as well

## `patch.resize`

Give patches more or fewer columns and rows of points. With more the surface
stays exactly as it is, with fewer it is as near to it as it can be. Needs the
files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `patches` (list of integer, required): their numbers in the entity, from 0.
  Brushes count as well
- `--columns` (integer): how many, an odd number from 3 to 63
- `--rows` (integer): the same

## `texture.set`

Lay the texture of sides out. What isn't given stays as it is, and with another
scale or angle the middle of the side keeps its place in the image. `layout` of
`brush.get` has the same numbers. Not for patches. Needs the files of the
engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--horizontal` (number): the scale, 1 as on a new brush: two texels in a unit.
  A negative one mirrors
- `--vertical` (number): the same from top to bottom
- `--degrees` (number): how far it is turned, counterclockwise
- `--right` (number): how far it is moved along its own edges, in units and less
  than one image
- `--up` (number): the same

## `texture.move`

Move the texture on sides and patches. Right and up are as you look at a side,
and along the image on a patch. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--right` (number, default `0`): how far, in units
- `--up` (number, default `0`): the same

## `texture.rotate`

Turn the texture on sides and patches, around the middle of each. Needs the
files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--degrees` (number, required): counterclockwise, as you look at it

## `texture.scale`

Make the texture on sides and patches larger or smaller, from the middle of
each. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--horizontal` (number, default `1`): how many times as wide, -1 mirrors it
  from left to right
- `--vertical` (number, default `1`): how many times as high, -1 mirrors it from
  top to bottom

## `texture.fit`

Stretch the texture on sides and patches so that whole images fit onto each,
turned as they are. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--horizontal` (number, default `1`): how many side by side
- `--vertical` (number, default `1`): how many one above the other

## `texture.reset`

Lay the texture on sides and patches out as on new ones: two texels in a unit,
and on a patch along the length of its surface. Needs the files of the engine.
Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none

## `texture.align`

Go on with the material and the texture of a side on others, over the edges
between them, as if all were one sheet that is folded there. A patch that begins
at an edge of the side is unrolled from there. On a parallel side the texture is
where it was. Needs the files of the engine. Changes files.

- `map` (string, required): like `game/a`, which is `maps/game/a.map`
- `entity` (string, required): its name, or `#<number>` as results have it for
  one without a name of its own. `#0` is the world. A shell takes # for a
  comment, so put it in quotes
- `brushes` (list of integer, required): their numbers in the entity, from 0.
  Patches count as well
- `--sides` (list of integer): only these sides of each brush, as `brush.get`
  numbers them. All of them if there are none
- `--from` (integer, required): the brush whose side it is
- `--fromSide` (integer, required): the side, as `brush.get` numbers them
- `--fromEntity` (string): the entity of that brush, the same one if there is
  none

## `game.start`

Start a game of the project that waits for orders. It is for `sk4 batch`: the
lines that follow play it, and it ends with the batch. No clock runs in it, 60
tics are a second. The same lines give the same game.

- `--map` (string): the map to begin with, `startMap` of the project if there is
  none, the menu if it is empty
- `--cvars` (`key=value`, default `{}`): cvars of the engine with their values
- `--draw` (`none` or `gl` or `webgpu`, default `"none"`): what draws the
  pictures. They need a GPU, but no window
- `--width` (integer, default `1280`): of the pictures
- `--height` (integer, default `720`): of the pictures
- `--timeout` (number, default `120`): end the game if an answer takes more
  seconds, 0 is never

## `game.stop`

End the game. It fails if the game can't end in order.

## `game.state`

Show the map, the tic and the player. The game stands still if `playing` is
false.

## `game.step`

Let the game run for some tics, 60 are a second.

- `tics` (integer, default `1`): how many

## `game.input`

Set what the player holds and where he looks, from the next tic on. What isn't
named is let go, the view stays.

- `--forward` (number, default `0`): from -1, back, to 1
- `--right` (number, default `0`): from -1, left, to 1
- `--up` (number, default `0`): jump with 1, crouch with -1
- `--at` (string): look at the screen of this entity, or at the middle of one
  without, once
- `--toward` (vector): look at this place, once. With `forward` the player walks
  there
- `--yaw` (number): look in this direction, 0 is along x and 90 along y
- `--pitch` (number): look up, below 0, or down, above it
- `--attack` (boolean, default `false`): fire, or press what is in front on a
  screen
- `--run` (boolean, default `false`): run instead of walking
- `--zoom` (boolean, default `false`): look through the weapon
- `--impulse` (integer): press once: 0 to 12 is a weapon, 13 reload, 14 and 15
  the next and the last weapon, 19 the PDA

## `game.find`

List the entities of the game, those that a script made too. All filters have to
fit.

- `--class` (string): a pattern with * and ? for the entityDef or the class in
  C++, like `monster_*` or `idDoor`
- `--name` (string): a pattern for the name
- `--near` (vector): only those whose origin is within `radius` of this place,
  the closest first
- `--radius` (number, default `256`): the distance for `near`
- `--limit` (integer, default `100`): show only so many, 0 for all. `total`
  counts them

## `game.get`

Show the state of an entity: place, health, what a door, a light, a mover or the
player does, animations, variables of its script, spawn arguments. `screens` is
where its GUIs are.

- `entity` (string, required): the name of an entity, or `player`
- `--physics` (boolean, default `false`): its bodies too

## `game.trigger`

Trigger an entity, as if the player had set it off.

- `entity` (string, required): the name of an entity, or `player`

## `game.call`

Call an event of an entity, like `open` of a door or `getOrigin`. Scripts call
the same ones.

- `entity` (string, required): the name of an entity, or `player`
- `event` (string, required): its name. The error for a wrong one lists all that
  the entity has
- `arguments` (list of string, default `[]`): numbers, `<x> <y> <z>`, texts and
  names of entities, all of them as strings

## `game.command`

Run a command of the console, like `god` or `setviewpos 0 0 64 90`, and show
what it prints.

- `command` (string, required): the command with its arguments

## `game.picture`

Write what the player sees into a PNG. The game has to be started with `draw`.

- `path` (path): the file, in the folder of the game in `.sk4` if there is none

## `game.check`

Fail with `check-failed` if a condition doesn't hold. All that are given have
to.

- `--entity` (string): the name of an entity, or `player`. Without it the
  condition is about `game.state`
- `--property` (string): a path into the JSON of `game.get`, or of `game.state`:
  `health`, `door.state`, `origin.z`, `script.AI_DEAD`, `player.weapon`
- `--equals` (string or number or boolean): the property has this value
- `--min` (number): the property is a number and not below this
- `--max` (number): the property is a number and not above this
- `--near` (vector): the property, `origin` if none is named, is a place within
  `within` of this one
- `--within` (number, default `16`): the distance for `near`
- `--exists` (boolean): whether there is such an entity or property at all

## `game.wait`

Let the game run until a condition holds, as `game.check` takes it. It fails
with `check-failed` if that takes too long.

- `--tics` (integer, default `600`): wait no longer than this, 60 are a second
- `--entity` (string): the name of an entity, or `player`. Without it the
  condition is about `game.state`
- `--property` (string): a path into the JSON of `game.get`, or of `game.state`:
  `health`, `door.state`, `origin.z`, `script.AI_DEAD`, `player.weapon`
- `--equals` (string or number or boolean): the property has this value
- `--min` (number): the property is a number and not below this
- `--max` (number): the property is a number and not above this
- `--near` (vector): the property, `origin` if none is named, is a place within
  `within` of this one
- `--within` (number, default `16`): the distance for `near`
- `--exists` (boolean): whether there is such an entity or property at all

## `test.run`

Run the tests of the project, each in a game of its own. {"test": "<name>"} on a
line begins one, with the parameters of `game.start` beside it, like "map". The
lines that follow are those of `sk4 batch`, and the first that fails ends the
test. Its log, the state of the game and a picture are in `.sk4/tests` of the
project then.

- `files` (list of path, default `[]`): the files with the tests, all
  `tests/**/*.jsonl` of the project by default
- `--name` (string): only tests with a name like this, with * and ?

## `test.list`

List the tests of the project.

- `files` (list of path, default `[]`): the files with the tests, all
  `tests/**/*.jsonl` of the project by default
- `--name` (string): only tests with a name like this, with * and ?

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
| `no-game` | 1 | the operation needs a running game, and there is none |
| `no-gpu` | 1 | nothing can be drawn on this machine |
| `game-failed` | 1 | the game reported an error, crashed or ended |
| `preview-failed` | 1 | the program that draws assets gave up, crashed or ended |
| `map-leaks` | 1 | the outside of the map can get in, see `details` |
| `timeout` | 1 | it took longer than it may |
| `check-failed` | 1 | the game is not in the state that was asked for |
| `tests-failed` | 1 | a test of the project failed |
| `changed-on-disk` | 1 | somebody else wrote the file since it was read |
| `nothing-to-undo` | 1 | there is no step to undo or redo |
| `step-blocked` | 1 | a step can't be undone or redone before another one |
| `batch-failed` | 1 | a line of an atomic batch failed, so nothing was written |
| `engine-error` | 3 | the engine gave up on the operation, others may work |
| `engine-broken` | 3 | the engine crashed or can't go on, sk4 ends |
