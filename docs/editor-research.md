# What id's editors teach us

Plan item 3.0: a study of the tools that shipped with Doom 3, before our CLI,
editing API, UI toolkit and editor (3.1-3.4) are designed. It says what they
did, what is worth keeping, what is broken, and what happens to each. It does
not design ours.

The code is id's first commit: `git show a9c49da:neo/tools/<path>`. Paths below
are relative to `neo/tools/` there, unless they are marked **today**, which
means our tree at `8420fd5`. All of it was read, none of it was run: it is
Windows-only MFC. A flaw listed here can be seen in the code.

## Main findings

1. **The live game was the editor.** Lights, sounds, particles, ragdolls and
   materials were edited in the running game, on the real objects. Only Radiant
   and the GUI editor worked on a copy. The engine side of this, `idGameEdit`,
   has no UI in it and is still in our tree.
2. **No tool could save a file without losing something**, except where
   `idDeclLocal::ReplaceSourceFileText` replaced one decl in its file. The rest
   lost comments, order, unknown keywords or precision. Maps lose data in
   `idMapFile`, which we still use.
3. **The operations are good, their boundaries are not.** The geometry of
   Radiant is mostly plain math on small structs. Around it, functions read the
   keyboard, the preferences and global selection lists, and repaint windows.
   Almost nothing can be called from a command line as it is.
4. **Undo was optional and it shows.** Radiant took snapshots that each caller
   had to ask for. Key/value, light and texture edits did not ask. The GUI and
   material editors used command objects, which is the better half of the idea.
5. **The preview used the game's own code** to turn key/values into lights,
   models and sounds. That is why it matched the game. It is the one
   architectural decision to repeat without changes.
6. **The knowledge of the domain is in data and in conventions**: `editor_*`
   keys in entityDefs, `name`/`target`/`model` rules, `light_*` keys, caulk,
   regions. Mods and maps depend on it, so it is a specification for us.

Sizes, to put the rest in proportion:

| Tool | Lines | Works on | Writes |
| --- | ---: | --- | --- |
| `radiant` | 59,000 | its own copy of the map | `.map`, `.reg` |
| `guied` | 12,800 | a GUI tree the engine parsed | `.gui` |
| `materialeditor` | 10,900 | dictionaries, applied live | `.mtr` |
| `common` | 9,700 | widgets | - |
| `af` | 8,100 | live `idDeclAF` | `.af` |
| `comafx` | 6,600 | widgets | - |
| `debugger` | 5,800 | another process | - |
| `decl` | 3,200 | text of a decl | any decl file |
| `particle` | 1,700 | live `idDeclParticle` | `.prt`, `.map` |
| `sound` | 1,300 | live speakers and the map | `.map` |
| `script` | 900 | text | `.script`, `.gui` |
| `pda` | 700 | decls | `.pda` |

### Terms

- **Reuse**: port the code, or call what is in our tree already.
- **Rebuild**: write it again, with the old code as the specification.
- **Leave**: not carried over.
- **Pure**: a function on data that needs no window. **Near pure**: the same
  after a parameter replaces a global. **Tangled**: has to be taken apart first.

### dhewm3

`dhewm3` (looked at 1.5.5, `505c5c8`) keeps the MFC tools, for Visual Studio
only, behind the CMake option `TOOLS`. It did **not** rewrite any of them in
Dear ImGui: ImGui draws its settings menu and nothing else
(`neo/framework/Dhewm3SettingsMenu.cpp`). Its fixes tell where tools hurt:
several views in one GL context broke the game's viewport (`31e2685`,
`5c1e1d7`), so did DPI and MSAA (`86866b7`, `b054261`), and missing models
crashed Radiant (`177740c`, `30adb22`). Only the [script
debugger](#script-debugger) was developed further. Most flaws below are still
there, such as the undo of the GUI editor's properties.

## The engine side

### Then

- `com_editors` is a bit mask of open tools, `com_editorActive` says that one
  has the focus (`framework/Common.h`). With Radiant or the GUI editor in front,
  `idSessionLocal::Frame` returned at once and the game stood still.
- Tools started from the console (`editor`, `editLights`, `editGUIs`, ...), from
  the command line, or **from the game**: looking at an entity and firing called
  its `ShowEditingDialog`, and that `common->InitTool`.
- `EDITOR_RADIANT` kept entityDefs from precaching their media
  (`DeclEntityDef.cpp`), so a tool could read every class cheaply.
- `EDITOR_GUI` kept `idWindow` from the shortcut for simple windows
  (`ui/Window.cpp:IsSimple`) and turned fatal errors into exceptions.

### Today

| Piece | State | Where |
| --- | --- | --- |
| `idGameEdit` | whole, with callers in `ui`, `dmap` and `aas` | `game/Game.h`, `game/GameEdit.cpp` |
| `idEditEntities`, `g_editEntityMode` 1-7 | in place: draws, selects, prints the name | `game/GameEdit.cpp` |
| `ShowEditingDialog` | called, ends in the empty `InitTool` | `framework/Common.cpp` |
| `idDragEntity`, `g_dragEntity` | in place | `game/GameEdit.cpp` |
| Replacing a decl in its file | in place, `Session.cpp` uses it | `framework/DeclManager.cpp` |
| `idDeclAF::Save`, `idDeclParticle::Save` | in place, nobody calls them | `framework/DeclAF.cpp`, `DeclParticle.cpp` |
| `com_editors` | only `EDITOR_AAS` is ever cleared | `framework/Common.cpp` |
| `+editor`, `+guieditor`, `+debugger`, `+materialEditor` | set a flag for tools that are gone | `Common.cpp:CheckToolMode` |
| Hooks of the GUI editor in the GUI parser | gone, but for `IsSimple` | `ui/Window.cpp` |
| Commands that open an editor | gone | - |

The last flags are a small trap: `+editor` turns off the precaching of media for
the whole run, and `+guieditor` turns every error into an exception that leaves
the session running (`idCommonLocal::Error`).

### `idGameEdit`

This is the seed of a shared API: virtual, exported by the game module, and free
of UI. It covers five areas.

| Area | Functions |
| --- | --- |
| Key/values to engine structs | `ParseSpawnArgsToRenderLight`, `ParseSpawnArgsToRenderEntity`, `ParseSpawnArgsToRefSound` |
| Posing models outside the game | `ANIM_*`, `AF_CreateMesh` |
| Live entities | `SpawnEntityDef`, `FindEntity`, `Entity*`, `AF_SpawnEntity`, `AF_UpdateEntities` |
| Selection and player | `GetSelectedEntities`, `AddSelectedEntity`, `TriggerSelected`, `Player*` |
| The map file of the level | `MapGetEntityDict`, `MapSetEntityKeyVal`, `MapAddEntity`, `MapEntityTranslate`, `MapSave`, ... |

What is wrong with it:

- **The live entity and the map are changed by separate calls.** Every tool
  repeats the pair `EntityTranslate` + `MapEntityTranslate`. If one is
  forgotten, the level and its file disagree, and nothing reports it.
- `MapGetUniqueMatchingKeyVals` does not return unique values.
- `MapGetEntitiesMatchingClassWithString` always compares with `soundgroup`,
  whatever the caller means by its string.
- `idEditEntities` keeps raw pointers to entities. Deleting a selected entity
  leaves one behind. `RemoveSelectedEntity` leaves `fl.selected` set.
- `EntityIsSelectable` compares the exact type, while the trace before it
  accepts derived types. In mode 3 only objects of `idAFEntity_Base` itself can
  be picked, no ragdoll of a class derived from it. Modes 6 and 7 show plain
  `idEntity` objects only.
- There is no undo, no result (an unknown name is ignored) and no notification
  of a change.

### A region can overwrite the map

This one is still in our tree and destroys work. `idMapFile::Parse` prefers
`<map>.reg` to `<map>.map` unless told otherwise, and `idGameLocal::LoadMap` and
`GetLevelMap` do not tell it. `saveLights`, `saveSelected` and `MapSave` then
write what was loaded to `<map>.map`. With a forgotten region file next to the
map, saving one light replaces the full level with the region.

### Commands and cvars that are tools already

They are registered today, and a CLI gets them for free. A star marks those that
the original treats as cheats. All of them print text for people, and the caller
gets no status back. This study did not run them.

| Job | Commands |
| --- | --- |
| Compile | `dmap`, `runAAS`, `runAASDir`, `runReach`, `renderbump`, `renderbumpFlat`, `roq` |
| Reload | `reloadDecls [all]`, `reloadModels`, `reloadImages`, `reloadGuis`, `reloadSounds`, `reloadSurface`, `reloadanims`\*, `reloadScript`\* (ends the map), `reloadARBprograms`, `reloadLanguage` |
| Look at decls | `listDecls`, `list*` and `print*` per type, `touch` |
| Look at assets | `listImages`, `listModels`, `printModel`, `listGuis`, `listAnims`, `listCollisionModels`, `collisionModelInfo`, `aasStats` |
| Look at the level | `listEntities`\*, `listSpawnArgs`\*, `listMonsters`\*, `listThreads`\*, `listLines`\*, `dumpGameState` |
| Change the level | `spawn`\*, `remove`\*, `trigger`\*, `teleport`\*, `setviewpos`\*, `script`\*, `bindRagdoll`\*, `deleteSelected`\* |
| Write to the map | `saveSelected`\*, `saveLights`\*, `saveMoveables`\*, `saveRagdolls`\*, `saveParticles`\*, each takes another map name |
| Try an asset | `testModel`\* (also `.prt`), `testSkin`\*, `testShaderParm`\*, `testAnim`\*, `testBlend`\*, `nextAnim`\*, `nextFrame`\*, `testLight`\*, `testPointLight`\*, `popLight`\*, `testFx`\*, `testSound`, `testGUI`, `testImage`\*, `testVideo`\* |
| Notes and pictures | `recordViewNotes`\*, `showViewNotes`\*, `screenshot`, `envshot`, `getviewpos`\* |
| Localize | `localizeGuis`\*, `localizeMaps`\* |

Cvars: `g_editEntityMode`, `g_dragEntity`, `g_testParticle` with
`g_testParticleName`, `g_showTargets`, `g_showTriggers`, `g_showEntityInfo`,
`g_showCollisionModels`, `af_show*`, `ai_show*`, `aas_show*`, `r_show*`,
`r_materialOverride`, `r_singleLight`.

`saveLights` writes too much. `idLight::SaveState` copies all spawn arguments,
and those hold the defaults of the entityDef by then. After one save every light
in the map has a copy of them, and a later change of the def does not reach it.
The commands should save what differs.

## Radiant

QERadiant's successor and the level editor. A level designer worked in this
order: open the map at the place where the game stood (`RadiantSync`), block out
brushes on a grid in a 2D view, texture faces in the 3D view, drop entities and
connect them, compile (`RunBsp`), press F2 to be back in the game.

### Architecture

- Everything is global: `g_qeglobals`, and the linked lists `active_brushes`,
  `selected_brushes`, `filtered_brushes`, `entities` (`radiant/EditorMap.cpp`).
  **Selection is the list a brush is in**, and so is the region. A brush cannot
  be both selected and filtered.
- `brush_t` (`radiant/QERTYPES.H`) stands for four things: a brush, the box
  around a patch, the box of a model, and a light with its handles. The comment
  at `PMESH.CPP:AddBrushForPatch` asks for it to be fixed.
- Data functions call the UI. `Brush_Move` reads the control key,
  `Brush_BuildWindings` updates the light preview through the camera window,
  patch functions refresh the patch inspector.
- About 130 commands are a table of name, key, modifiers and id
  (`MainFrm.cpp:g_Commands`), and a file can remap the keys. Undo is started in
  the menu handlers, not in the operations they call.

Verdict: **leave** the architecture. The table of named commands is worth
repeating, if the commands are the API and not the menu.

### Brushes and faces

`radiant/EditorBrush.cpp`, 5,200 lines. A brush is a list of faces. A face has
three points for its plane, a material and a 2x3 texture matrix. Windings are
derived.

| Operation | Function | UI today | Verdict |
| --- | --- | --- | --- |
| Polygon of a face from all planes | `Brush_MakeFaceWinding` | pure | rebuild on `idWinding` |
| Planes, windings, bounds, texture | `Brush_Build` | near pure | rebuild |
| Box, N sides, cone, sphere | `Brush_Create`, `Brush_MakeSided`, `Brush_MakeSidedCone`, `Brush_MakeSidedSphere` | near pure (view axis) | rebuild |
| Split by a plane | `Brush_SplitBrushByFace` | pure | rebuild |
| Convexity test, best split | `Brush_Convex`, `Brush_BestSplitFace` | pure | reuse |
| Move a vertex or an edge | `Brush_MoveVertex` | near pure | rebuild, same rules |
| Drag or shear faces | `Brush_SelectFaceForDragging`, `Brush_SideSelect` | tangled (drag state) | rebuild |
| Ray against a brush or a model | `Brush_Ray`, `Brush_ModelIntersect` | pure, near pure | rebuild |

Keep:

- **Vertex moves stay convex.** `Brush_MoveVertex` cuts the triangles at the
  vertex off their faces, moves it as far as the first plane that would make the
  brush concave, and merges faces that are flat again. A vertex may not land on
  another one, and positions snap to 1/8 unit. The rule is better than an error
  message after the fact.
- **Faces that touch move together.** `Brush_SelectFaceForDragging` also takes
  coplanar faces of the other selected brushes, so a wall made of ten brushes
  gets thicker in one drag.
- **Clicking beside a brush** grabs the faces that look at the cursor
  (`Brush_SideSelect`). No handle has to be hit.
- **Untouched planes are written back as they were read** (`BrushFromMapBrush`,
  `BrushToMapPrimitive`, `originalPlane`). Without this every save moves every
  plane by a rounding error.
- Pictures for what has no model: `Brush_DrawCombatNode` (distance, field of
  view and offset of a combat node), `DrawSpeaker` (min and max distance),
  `DrawProjectedLight`, `Brush_DrawCurve`, `Brush_DrawFacingAngle`.

Flaws:

- The guard for untouched planes compares with a tolerance of 0.01, so a smaller
  edit is silently dropped at save. It also compares coordinates of the entity
  with those of the world: a brush of an entity that is not at the origin always
  counts as changed.
- `Brush_MoveVertex` writes to `movefaces[64]` without a check. A misplaced
  bracket makes one of its tests for a bad plane always false:
  `!plane.FromPoints( ... ), false`.
- `DRAG.CPP:MoveSelection` loops over the selected brushes to move a vertex, and
  passes the first brush every time.
- `Brush_Clone` and `Brush_FullClone` do not copy the key/values of a brush.
  Undo uses the second, so an undo removes them. Cloning reverses the order of
  the faces.
- `Brush_Move` writes the origin of an entity as integers, unless only entities
  are moved. An origin off the unit grid is truncated.

### Texture projection

`radiant/EditorBrushPrimit.cpp`. A face stores a 2x3 matrix from a 2D base in
its plane to texture space. `ComputeAxisBase` derives the base from the normal.
The engine has the same function (**today**
`idlib/MapFile.cpp:ComputeAxisBase`), and the two must agree in every bit or
textures jump. `ComputeAxisBase` should become public there, with one user more.

| Operation | Function | UI today | Verdict |
| --- | --- | --- | --- |
| Matrix to shift, rotation, scale and back | `TexMatToFakeTexCoords`, `FakeTexCoordsToTexMat` | pure | reuse |
| Keep a texture in place while moving | `Face_MoveTexture_BrushPrimit` | pure | reuse |
| The same for any transformation | `TextureLockTransformation_BrushPrimit` | near pure (globals) | reuse |
| Fit w times h | `Face_FitTexture_BrushPrimit` | near pure (image size) | reuse |
| Flip, scale, shift | `Face_FlipTexture_BrushPrimit`, `Face_SetExplicitScale_BrushPrimit`, `Face_ShiftTexture_BrushPrimit` | near pure | rebuild |
| Continue the texture of a patch on a face, and back | `Select_ProjectFaceOntoPatch`, `Select_CopyPatchTextureCoords` | tangled (selection) | rebuild |
| Solve a matrix from three points | `MatrixForPoints` | pure | reuse |

The image size matters because people think in texels and the format in repeats.
A command line needs it without loading a texture.

Flaws: `Face_GetScale_BrushPrimit` computes `a / (*s) ? (*s) : 1.0f`, which is
`*s` whenever it is not zero, so the rotation in the inspector is wrong. It also
uses the face before it checks it for null. `Face_RotateTexture_BrushPrimit`
turns around the origin of the entity, not the center of the face, so the
texture slides away.

### CSG and caulk

| Operation | Function | How | Verdict |
| --- | --- | --- | --- |
| Hollow | `CSG.CPP:CSG_MakeHollow` | a wall per face, one grid step thick, inside | rebuild, walls overlap in the corners |
| Subtract | `CSG_Subtract`, `Brush_Subtract` | splits by each plane, merges the fragments back | rebuild |
| Merge | `CSG_Merge`, `Brush_Merge`, `Brush_MergeList` | only if the union is convex | rebuild |
| Autocaulk | `autocaulk.cpp:Select_AutoCaulk` | hidden faces get the caulk material | rebuild |

Keep: subtract skips materials with `CONTENTS_NOCSG` and merges its fragments,
so a hole in a wall doesn't leave eight slivers. Autocaulk skips brushes with a
`system/` face, and does not trust a transparent neighbour.

Flaws: merging copies the old `texdef` and not the matrix, so alignment is lost.
With "only the shape counts" it loses materials as well. Autocaulk compares
bounding boxes instead of polygons, and can caulk a face that is seen behind a
slanted neighbour. `CSG_Subtract` treats the bounding brush of a selected patch
as a cutter.

### Patches

`radiant/PMESH.CPP`, 4,500 lines. A patch is a grid of control points with
texture coordinates, 3 to 15 in each direction from the menu. The engine's
`idSurface_Patch` subdivides it, in the editor as in `dmap`, so the preview is
the truth.

| Operation | Function | UI today |
| --- | --- | --- |
| Flat patch, cylinder, cone, bevel, endcap from a brush | `Patch_GenericMesh`, `Patch_BrushToMesh` | tangled (view, selection) |
| Insert, remove, spread rows and columns | `Patch_InsertColumn`, `Patch_RemoveRow`, `Patch_DisperseRows`, ... | near pure |
| Invert, transpose | `patchInvert`, `Patch_Transpose` | near pure |
| Join two along an equal edge | `Patch_Weld`, `Patch_Combine` | near pure |
| Close the ends | `Cap`, `CapSpecial`, `Patch_CapCurrent` | tangled |
| Give it a thickness | `Patch_Thicken` | tangled |
| Bend | `Patch_BendToggle`, `Patch_BendHandleTAB`, `Patch_BendHandleENTER` | tangled, a state machine |
| Natural texture from arc length | `Patch_Naturalize` | near pure |
| Fit, cap texture, shift, scale, rotate | `Patch_FitTexture`, `Patch_CapTexture`, ... | near pure |
| Normals, seams included | `Patch_MeshNormals` | pure |

Verdict: **reuse** the grid math with `idSurface_Patch` under it, **rebuild**
creation, caps and bending, **leave** the box brush around each patch (its
rebuild says "Total hack job").

Keep:

- Curves are made **from a brush**: block out a box, turn it into a cylinder or
  a bevel. The box gives place, size and axis.
- Natural texturing uses the length along the control points, so texels keep
  their size on a pipe. This is what makes curves usable.
- A cap finds out whether its edge is closed, and what it makes is grouped with
  the patch in a `func_static`.

Flaws: `Patch_BrushToMesh` and `Patch_GenerateGeneric` truncate the distance
between points to integers. `Patch_Restore` copies the saved points into the
patch without allocating again, and writes out of bounds if the patch has shrunk
since. `Cap` has room for 9 points across. `Patch_ApplyMatrix` ignores its snap
parameter. The key/values of a patch are read and never written, see
[Formats](#data-formats).

### Selection and mouse

`radiant/SELECT.CPP`, `DRAG.CPP`, `VERTSEL.CPP`. `Test_Ray` is the picker: drag
handles first, then the nearest hit, with flags for entities first, single
faces, no curves, no groups. Holding alt and shift **cycles through overlapping
objects**. The first click selects the whole entity, the next one the brush in
it.

Mouse, in the 3D and the 2D views (`Drag_Begin`):

| Buttons | Meaning |
| --- | --- |
| left | drag the selection, its faces if the click is beside it, or draw a new brush (2D) |
| shift + left | select or deselect |
| ctrl + shift + left | select a face |
| ctrl + left | shear |
| middle | pick up material and alignment |
| ctrl + middle | put them on a brush |
| ctrl + shift + middle | on a face |
| shift + middle | only the material |
| right drag | fly and look (3D) |

Keep:

- Picking materials off the world and putting them down with the same button is
  faster than any browser.
- Shift locks a drag to one axis, ctrl turns in steps of 15 degrees.
- `Select_CompleteTall`, `PartialTall`, `Touching` and `Inside` use a brush as
  the selection volume. "All of this type" and "everything it targets"
  (`Select_AllOfType`, `Select_AllTargets`) are queries, as useful to an agent
  as to a person.
- Filters by kind (`FilterBrush`): caulk, clip, triggers, portals, hidden,
  outside of the vertical clip. Filtered brushes cannot be picked.

Flaws: `Select_Scale` scales brushes and leaves the origins of entities.
`Select_ApplyMatrix` truncates origins to integers. Filters look for parts of
material names, such as `clip` or `trig`, while the material itself says what it
is.

Verdict: **rebuild**. Queries belong in the API, picking needs only a ray, the
mouse belongs to the editor.

### Grid, clipper, region

- **Grid**: powers of two, 0.125 to 64 on the number keys
  (`MainFrm.cpp:OnGrid1`). Vertices, clip points, drags and hollow walls use it.
  Off-grid brushes are the usual cause of leaks. **Rebuild**, the step is a
  parameter of the operation.
- **Clipper** (`XYWnd.cpp:DropClipPoint`, `ProduceSplits`, `Clip`, `SplitClip`,
  `FlipClip`): two points in a 2D view, a third is made up along the view axis,
  preview of both halves, enter to cut, shift-enter to keep both. **Rebuild**
  over the plane split.
- **Region** (`EditorMap.cpp:Map_RegionXY`, `Map_RegionTallBrush`,
  `Map_RegionSelectedBrushes`): hide everything outside, save a `.reg` closed by
  six walls with the player's start at the camera, and `dmap` that. A designer
  saw a change lit in seconds. **Rebuild**, as the partial compile matters more
  than the hiding.
- Flaw: the two horizontal walls of a region are 1,024 units thick and grow
  **into** it from floor and ceiling (`AddRegionBrushes`). Regions of full
  height hide this. A region made from a brush or a selection is filled by them.

### Camera and preview

`radiant/CamWnd.cpp`. The right button flies: the distance to the center of the
window is the speed, with a dead zone (`Cam_MouseControl`). Page keys step
through floors (`Cam_ChangeFloor`), handy in stacked levels.

`CCamWnd::BuildRendererState` turns all world brushes into one render model,
adds it to an `idRenderWorld` of its own, and gives each entity what the game
would (`BuildEntityRenderState`, through `idGameEdit`). The renderer draws it as
any other world: real lights, shadows, materials and animation.

Keep:

- **One renderer, one interpretation of key/values.** Radiant also posed models
  in the frame that the entity's `anim` and `frame` keys name, and played
  speakers in a sound world of its own
  (`EditorEntity.cpp:Entity_UpdateSoundEmitter`).
- No compile is needed to see light. The price is that there are no portals:
  everything in the frustum is drawn.
- Selecting a camera's target shows the view of the camera (`UpdateCameraView`).

Flaws: a changed brush rebuilds the **whole** world, so people pressed F7 when
they wanted to look. The caption had a star while the picture was old. The
preview is another world than the live game: moving a light in Radiant does not
move it in the level that is loaded behind it.

Verdict: **rebuild**, keep the principle. With a model per brush or per chunk
the rebuild is no issue. The renderer already draws several worlds and views in
a frame, for GUIs with 3D windows (**today** `ui/RenderWindow.cpp`).

### Entities

`radiant/EditorEntity.cpp`, `ECLASS.CPP`, `EntityDlg.cpp`.

**entityDefs describe their own UI.** `EClass_InitFromDict` reads:

| Key | Meaning |
| --- | --- |
| `editor_usage`, `editor_usage1`, ... | description of the class |
| `editor_color`, `editor_material` | how its box is drawn |
| `editor_mins`, `editor_maxs` | its size. `?` means that it is made of brushes |
| `editor_var <key>` | a string key with a help text |
| `editor_int`, `editor_float`, `editor_bool`, `editor_color <key>` | the same with a type |
| `editor_mat`, `editor_model`, `editor_gui`, `editor_snd` | the same, picked in a browser |
| `editor_copy` | take these from another class |
| `editor_rotatable`, `editor_showangle`, `editor_mover` | which handles it gets |
| `editor_light`, `editor_env`, `editor_ragdoll`, `editor_combatnode` | special drawing |

Content that ships with the game and mods is full of them. This is a schema: an
inspector, the validation in a CLI and the help for an agent can all come from
it. It lacks units, ranges, enumerations and defaults. A few classes are known
by name instead: `light`, `path`, `target_null`, `worldspawn`, `speaker`,
`func_emitter`, `func_splat`, `func_liquid`.

**Conventions** that every tool has to respect:

- `name` is unique, `<classname>_<n>`, with `radiant_nameprefix` in front if
  set, so that two people can work on one level (`Entity_Name`).
- An entity made of brushes has `model` equal to `name`. Renaming changes both.
- Connections are keys: `target`, then the next free `target1`, `target2`, ...
  (`QE3.CPP:ConnectEntities`).
- `rotation` (nine numbers) wins over `angle`. `angle` -1 is up and -2 down
  (`EditorBrush.cpp:Entity_GetRotationMatrixAngles`). Movers use `movedir`.
- `light_origin` and `light_rotation` detach a light from its model.
- Brushes of an entity are stored relative to its `origin`, those of
  `worldspawn` are absolute.

**Curves** are values in the entity: `curve_CatmullRomSpline` or `curve_Nurbs`,
with `n ( x y z ... )`. Points are added at the end, inserted, deleted and
dragged (`EntityDlg.cpp:AddCurvePoints`, `InsertCurvePoint`,
`UpdateEntityCurve`). **Rebuild** on `idCurve_Spline`, which is in `idlib`.

Keep: pasting renames entities and keeps connections among the copies
(`Map_ImportBuffer`). Values can be set on all selected entities.

Flaws:

- **None of it can be undone.** `EntityDlg.cpp` and `LightDlg.cpp` contain no
  call to the undo system.
- Pasting only remaps `target`, not `target1` and up, nor any other key that
  holds a name (`bind`, `cinematicCamera`, script calls). The copy then works
  with the original.
- The preview's `anim` and `frame` are written to the entity, and so to the map.

Verdict: **reuse** the `editor_*` keys and the conventions, **rebuild** the
inspector from the schema. Connections need the list of keys that hold names.
Their only source is the game code.

### Lights

`radiant/LightDlg.cpp` served Radiant and the running game.
`CLightInfo::FromDict` and `ToDict` turn key/values into a typed light and back,
which is pure and the right shape.

A point light has `light_radius`, `light_center` and `parallel`, a projected one
`light_target`, `light_right`, `light_up`, and optional `light_start` and
`light_end`. Both have `_color`, `texture`, `falloff`, `noshadows`, `nospecular`
and `nodiffuse`.

Keep: **"apply differences"** (`OnApplyDifferences`) sends only the values that
were changed in the dialog to all selected lights. Forty lights get a new colour
and keep their radii. The handles in the 2D view (`XYWnd.cpp:RotateLight`,
`UpdateActiveDragPoint`) keep right and up at right angles to the target.

Flaws: `ToDict` deletes and writes every key, so defaults become explicit. The
list of textures holds only materials in `lights/` and `fogs/`. A light with any
other loses its `texture` on apply.

Verdict: **rebuild** as a typed view on key/values that writes changes only.

### Undo

`radiant/Undo.cpp` copies the touched brushes and entities before and after
(`Undo_Start`, `Undo_AddBrushList`, `Undo_EndBrushList`, `Undo_End`), 64 steps
or 2 MB. A step has a name, which the menu shows.

Snapshots are simple and cannot be wrong in the way inverse operations can. But
the caller has to list what it will touch:

- `Select_ShiftTexture` and the functions to scale, rotate, fit and flip a
  texture start and end a step without adding a brush. The step is empty, and
  starting it has cleared the redo list.
- `FindReplaceTextures`, the entity inspector and the light editor don't start
  one.

Verdict: **leave** the code. An operation has to record its own changes, so that
forgetting is impossible.

### Files, autosave, compile

- `Map_SaveFile` renames the old file to `.bak` and writes the new one. It
  ignores the result of the write and reports success.
- Saving normalizes: `FixFloats` rewrites origins and colours with `%g` (six
  digits), a `model` is added, entities without brushes are deleted
  (`Entity_PostParse`). Radiant also puts faces in reverse order. Small edits
  give big diffs.
- `QE_CheckAutoSave` alternates between two files or writes numbered snapshots,
  never during a drag. It also marks the map as saved, so closing doesn't warn
  although the real file is old.
- `RunBsp` compiles in the process, which blocks the editor, or starts a second
  engine with `+dmap editorOutput`. After a leak `PointFile.cpp` walks the
  camera along the `.lin` file from the entity to the hole.
- Copy and paste is map text (`Map_SaveSelected`, `Map_ImportBuffer`), so it
  works across instances and in a mail. Clone uses it too.

Verdict: **rebuild** all. Keep map text as the clipboard, the numbered
snapshots, compiling in another process, and following a leak.

### Smaller parts

| Part | Source | Verdict |
| --- | --- | --- |
| Surface inspector | `SurfaceDlg.cpp` | rebuild. Half of the buttons are empty functions, and Cancel does not restore |
| Patch inspector: one point by row and column | `PatchDialog.cpp` | rebuild |
| Media browser with preview, for materials, models, sounds, particles, GUIs | `DialogTextures.cpp`, `PreviewDlg.cpp` | rebuild. One browser for all kinds is right. It shows comments from `models/models.commented` |
| Selection to a collision model | `CamWnd.cpp:Select_ToCM` | rebuild, `cm` writes the file already |
| Camera splines, `.camera` files | `splines.cpp`, `DlgCamera.cpp` | leave. Half is stubs, the game uses MD5 cameras and curves |

## GUI editor

`guied`, by Raven: its window says "Quake IV GUI Editor". A visual editor for
`.gui` files: canvas, tree of windows, properties, scripts.

**How it worked.** The engine parsed the file into its own `idWindow` tree. With
`EDITOR_GUI` set, the parser hung an `rvGEWindowWrapper` on each window and gave
it the source text of every key (`ui/Window.cpp:Parse`). The canvas drew the
real windows. Edits went into the wrapper's three dictionaries (state,
variables, scripts) and from there into the live window. `Viewer` ran the saved
file with input.

Keep:

- **The undo stack** (`GEModifierStack.cpp`). An edit is an object with `Apply`,
  `Undo` and `Merge`. Steps of one drag merge into one, and the mouse button
  ends the merge. Moves, sizes, keys, order, insert and delete all go through
  it. It is the best design of all the tools.
- The canvas (`GESelectionMgr.cpp`, `GEWorkspace.cpp`): eight handles, arrows
  move and shift-arrows resize, snap to grid, align and equalize to the first
  selected window, a menu of everything under the cursor.
- A `rect` that is an expression can't be dragged
  (`rvGEWindowWrapper::CanMoveAndSize`). A tool has to know which values are
  computed.

Flaws:

- **Undo of a property does nothing.** `rvGEKeyValueModifier::Undo` sets the new
  value again. Edits in the scripts dialog bypass the stack, and it clears the
  old scripts before it has parsed the new ones, so a typo loses them.
- **Saving changes the program** (`GEWorkspaceFile.cpp:WriteWindow`): comments
  are gone, `#include` and `#define` are expanded, two `onTime 0` blocks become
  one, everything is sorted by kind.
- `sliderDef`, `markerDef`, `fieldDef` and the game windows of the arcade
  machines are not recognized when they are wrapped, and are **written as
  `windowDef`**.
- Rectangles are rounded to integers. Time stands at 0, so nothing animates on
  the canvas.

Not separable: document, window and wrapper are one object. Verdict:
**rebuild**, with a document of its own that keeps the source text. Take the
stack and the canvas behaviour. The engine still draws and runs the preview. It
serves `.gui` content of Doom 3 and mods, not our toolkit, so it is not urgent.

## Material editor

`materialeditor`, added for the expansion. A tree of all materials, stages of
the selected one, a property grid, a preview, a text view.

**Document model.** `MaterialDocManager` holds the open documents, and views
implement `MaterialView` (`MV_OnMaterialChange`, `MV_OnStageAdd`, ...). A view
never knows another view. A `MaterialDoc` is a dictionary for the material and
one per stage. Edits are command objects (`MaterialModifier.cpp`).

**Live.** Apply sets the text of the decl and parses it
(`MaterialDoc::ApplyMaterialChanges`), and each surface in the running game
changes. Save writes it with `ReplaceSourceFileText`. The split between "try"
and "save" exists for one material, a file and all.

Keep:

- The document with observers, above all else.
- Apply and Save as two steps.
- **The schema of keywords is a data file**, `MaterialEditorDefs.med`: group,
  type, display name, help (`MaterialDef.cpp`). The file itself is not in id's
  source release.
- A stage can be switched off to see what it does. Saving switches all on.

Flaws:

- **Saving drops what the schema doesn't know.** `ParseMaterial` and
  `ParseStage` skip unknown tokens in silence, and `GenerateSourceText` writes
  known ones. Comments and the order are lost too. A directive that appears
  twice survives once.
- Numbers go through `atof`: an expression in a numeric field becomes a
  constant. Numeric keywords are written although the source had none.
- `GenerateSourceText` returns the buffer of a local `idFile_Memory`, which is
  freed by then.
- Changing the source text clears the undo history. `SetAttributeInt` and
  `SetAttributeFloat` ignore their `addUndo`.

Mostly separable: `MaterialDoc` shows message boxes on errors and is data
otherwise. Verdict: **rebuild** on a lossless syntax tree. Take the observer,
the schema and the two steps.

## Decl editor and the decl manager

`decl`. The browser (`DialogDeclBrowser.cpp`) shows all decls, scripts and GUIs
in one tree by type and path, filtered by a pattern for the name and by text
**in** the decl. Double click opens the special editor of a type if there is
one, else a text editor for that one decl.

`DialogDeclEditor.cpp` checks that braces match, then **Test** parses the text
in the live engine without writing, and **OK** writes. If the file changed on
disk, it offers to reload first.

Below it is the best piece of tool code in the engine (**today**
`framework/DeclManager.cpp`):

- `idDeclFile::LoadAndParse` remembers offset, length and line of each decl in
  its file.
- `ReplaceSourceFileText` replaces exactly these bytes, and shifts the others.
  It refuses if size, time or checksum of the file are not what was loaded.
- The text of a decl starts where the one before it ends. The comments above a
  decl belong to it, and a generator that writes only `name { ... }` deletes
  them.
- It writes to `fs_devpath`. A decl from a pk4 becomes a loose file there that
  wins over the pk4: right for a mod.

Flaws:

- Test puts the old text back and invalidates the decl, so the next one to look
  it up gets the old version. It only shows as long as nobody asks.
- A brace test is no parse. Errors of the real parser go to the console, and the
  dialog closes happily.
- `CreateNewDecl` puts each new decl at the end of the file as it is on disk.
  Create two in one file, save the first, the second and the first again, and
  the last save overwrites the second: decls at the same offset are not shifted.
- `RenameDecl` renames in memory only: neither the text nor any reference
  follows.
- `idDeclParticle::Save( fileName )` cannot save under another file:
  `CreateNewDecl` returns the decl that exists.
- `reloadDecls` doesn't see new files.

`DialogEntityDefEditor.cpp` is unfinished, and nothing opens it. It edits one
entityDef as key/values and shows inherited ones with a star. It mixes up `=`
and `==` when it compares keys, and shows the values of one parent. The idea is
right: show where a value comes from.

Verdict: **reuse** the replacement in the decl manager as the base for all decl
types, with fixes. **Rebuild** browser and text editor. The queries (by name, by
text, by type) need no UI and are the first things a CLI should have.

## Particle editor

`particle/DialogParticleEditor.cpp`. Edits the `idDeclParticle` that the game is
drawing. Every slider writes to the stage in place (`DlgVarsToCurStage`) and the
emitters in the level follow.

Three ways to look at it: a test model in front of the player, `g_testParticle`
for impact, muzzle and flight, and an emitter that was picked in the level
(`g_editEntityMode 4`). A button drops a new `func_emitter` 80 units in front of
the player, others nudge it by 8.

Keep: seeing an effect at its place, in its light, at once. A stage can be
hidden or copied with one click.

Flaws: no undo and no cancel, `reloadDecls` is the way back.
`idDeclParticle::RebuildTextSource` drops comments and rounds to three digits.

Separable: the data, its parser and its writer have no UI (**today**
`framework/DeclParticle.cpp`). Verdict: **reuse** those, **rebuild** the panel
from a description of the fields.

## Articulated figure editor

`af`. Bodies (shape, joint, density, friction), constraints (type, anchor,
limits) and settings of ragdolls.

Every change calls `idGameEdit::AF_UpdateEntities`, which rebuilds each ragdoll
in the level that uses the figure. The view tab only sets cvars
(`af_showBodies`, `af_highlightConstraint`, `g_dragEntity`, `g_gravity`), all
still there. The workflow: spawn one, drag it around by hand, change a limit,
drag again.

Keep: testing by dragging, highlighting what the panel has selected, and
**Cancel**, which works here: `AF_UndoChanges` parses the text of each changed
decl again.

Flaws: `idDeclAF::Save` ignores errors and returns true. The generated text
drops comments, and its header asks not to edit it by hand.

Separable: `idDeclAF` is UI-free (**today** `framework/DeclAF.cpp`). Verdict:
**reuse** the data and the debug drawing, **rebuild** the panel.

## Sound editor

`sound/DialogSound.cpp`. A tree of sound shaders by file, a tree of the wave
files, and those in use on the map. A click plays the sound, a double click
gives it to the selected speakers. Speakers are picked in the level
(`g_editEntityMode 2`), dropped in front of the player, nudged by 8, selected by
`soundgroup`, louder or quieter by 1 dB for the whole selection.

Keep: relative volume for a selection. "In use on this map" as a filter.
Speakers without a sound are drawn in magenta (**today**
`idEditEntities::DisplayEntities`).

Flaws:

- **Apply gives all selected speakers the name of the first.**
  `CDialogSound::Get` writes `name` with the other values, and `ApplyChanges`
  copies them to each entity in the map file.
- The list of speakers selects nothing: it asks by name, and the function
  compares `soundgroup`.
- Apply writes all keys with their defaults, as the light editor does. There is
  no undo.

Tangled with its dialog, but all it does goes through `idGameEdit`. Verdict:
**leave** the code. Its features are entity edits plus an asset browser that can
play.

## PDA editor

`pda/DialogPDAEditor.cpp`. A form for the PDAs of characters and their e-mails,
one decl each. Deleting, audio and video logs are empty functions. Saving writes
`icon` as empty and loses the one that was set. Quotes in the text of a mail
break the file.

Verdict: **leave**. The decl editor plus a schema for the five types covers it.
One idea to keep: a new mail takes the next free name and joins the PDA in one
step. Operations that span two decls are common.

## Script editor

`script/DialogScriptEditor.cpp`. A text editor for `.script` and `.gui` with
completion and parameter hints for script events. The hints come from **parsing
`script/doom_events.script`**, comments included (`InitScriptEvents`), so
documentation and help are the same text.

It saves the whole file as it is and turns line ends into CRLF. Nothing compiles
the script on save, and `reloadScript` ends the running map.

Verdict: **leave**. People and agents have better text editors. Keep the event
list as data for a CLI (`doom_events.script` as JSON), and compile checks with
file and line. A language server is the modern form, later.

## Script debugger

`debugger`, by Raven. A second instance of the engine (`+debugger`) as the
client, connected to a running game by UDP on ports 27980 and 27981:
breakpoints, step into and over, call stack, threads, watches, values in a
tooltip, the game's console.

Messages are a 16-bit id and raw fields (`DebuggerMessages.h`). The client sends
connect, disconnect, add breakpoint (once, line, id, file), remove breakpoint,
break, resume, step into, step over, and inspect a variable (depth, name), the
call stack or the threads. The game answers with the values as text, and sends
break (line, file), resumed and print.

**In id's release it was switched off.** The calls in `Common.cpp` are commented
out, the interpreter does not call `CheckBreakpoints` at all, and the client has
two errors that no compiler accepts (`mServerAdrt` in `DebuggerClient.cpp`,
`mProgram.CompileFile` on a pointer in `DebuggerScript.cpp`).

Keep:

- The check per **line** instead of per statement, and stepping over by the
  depth of the call stack (`rvDebuggerServer::CheckBreakpoints`).
- Compiling the script to know which lines can hold a breakpoint.

Flaws:

- The game is stopped with `SuspendThread` on the main thread. It cannot draw,
  and whatever lock it held stays taken. There is no thread to suspend on the
  web.
- Packets can get lost, nothing is acknowledged, and a long call stack has to
  fit into one.
- Stepping dereferences the interpreter of the last break, without a check that
  there was one.
- Run to cursor and step out are in the menu and do nothing. The client has a
  flag for breakpoints that work once, and never sets it.

`dhewm3` repaired it: threads of SDL, addresses in cvars, breakpoints that work
once, a list of scripts, off by default. The protocol stayed.

Verdict: **leave** the client and the protocol, **rebuild** the server. The
Debug Adapter Protocol has all of these messages and gives us VS Code and others
for nothing. The game should stop by running a message loop inside the
interpreter, which on the web needs its own answer.

## `common` and `comafx`

Widgets for Windows. Verdict: **leave** all of the code. As a list of what a
toolkit has to have:

| Widget | Source | Used for |
| --- | --- | --- |
| Property grid, tree of properties | `common/PropertyGrid.cpp`, `common/PropTree` | inspectors. Items: text, number, choice, check, colour, file, button |
| Panels that fold | `common/RollupPanel.cpp` | tool panels |
| Tree from paths, with search into a second tree | `comafx/CPathTreeCtrl.cpp` | browsers |
| Text with syntax colours, completion, parameter hints, matching braces | `comafx/CSyntaxRichEditCtrl.cpp` | decls, scripts |
| Colour picker with a multiplier over 1 | `comafx/DialogColorPicker.cpp` | lights, materials |
| Engine view in a window | `radiant/GLWidget.cpp` | previews |

Keywords for colouring came from files such as `editors/material.def`, which are
not in id's source release.

## Verdicts

| Part | Verdict | Why |
| --- | --- | --- |
| `idGameEdit` | reuse, extend | UI-free, tested by its callers in the engine |
| Replacing a decl in its file | reuse, fix | the only lossless write there is |
| `editor_*` keys, naming, connections, light keys | reuse | a contract with content and mods |
| Data of particles and ragdolls with their writers | reuse | UI-free, in our tree. The writers become lossless |
| Texture projection | reuse | pure, and has to match the engine's bits |
| Patch grid math | reuse | near pure, on the engine's `idSurface_Patch` |
| Existing console commands | reuse | in place, but need results a program can read |
| Brush operations, CSG, clipper | rebuild | good rules, tied to globals. `idWinding` does the hard part |
| Patch creation, caps, bending | rebuild | tied to selection and view |
| Preview | rebuild | right principle, rebuilt the whole world for each change |
| Selection, picking, drags | rebuild | patterns are good, code is state in globals |
| Entity inspector, light editor | rebuild | from the schema, writing changes only, with undo |
| Region compile | rebuild | fast feedback, but the walls are wrong and it can eat a map |
| Undo | rebuild | command stack of the GUI editor, recorded by the operations |
| GUI editor | rebuild, late | needs a document of its own |
| Material editor | rebuild | needs a lossless syntax tree. Keep observer and schema |
| Decl browser and text editor | rebuild | small |
| Particle and ragdoll panels | rebuild | from descriptions of fields |
| Script debugger | rebuild the server | the client is any DAP client |
| Sound editor, PDA editor, script editor | leave | covered by entities, decls and a text editor |
| Camera splines, OBJ export, Quake leftovers | leave | dead or replaced |
| `common`, `comafx`, all of MFC | leave | our toolkit takes the place |

## Operations of a shared editing API

What the old tools show it has to cover. A list, not a design.

**Project and assets**

- Find assets by type, name pattern, text inside, and use on a map.
- Read, check, create, change, rename and delete a decl. Try a text in the
  running engine without saving it, and go back.
- Where does this come from: file, line, pk4 or loose, parent of an inherited
  value.
- What refers to it. No old tool could answer that, and renaming needs it.
- Reload what changed on disk, new files included.
- Size and properties of an image without a GPU.
- Compile a map, a region, AAS. Results as data: errors with a place, the leak's
  path.

**Map and entities**

- Open, save, save under another name, snapshot. Import and export a part as
  text.
- Create an entity of a class, with brushes or without. Delete, duplicate,
  rename with all references.
- Set, remove, find and replace keys, on one or on many. Typed views: light,
  speaker, curve, rotation.
- Connect, disconnect, list connections in both directions.
- Move brushes between entities, group and ungroup, set the origin.
- Describe a class: keys, types, help, from the `editor_*` keys.
- Check a map: names used twice, dead targets, unknown classes and materials,
  degenerate brushes, brushes off the grid.

**Geometry**

- Make primitives. Move, rotate, scale, mirror, with a grid step and with or
  without texture lock.
- Move faces, edges and vertices, and stay convex. Split by a plane.
- Hollow, subtract, merge, caulk what is hidden.
- Patches: create from a box, rows and columns, weld, cap, thicken, bend,
  subdivisions.
- Texture: material of a face, brush or selection, shift, scale, rotate, fit,
  flip, natural, copy alignment from one face to another.

**Selection and views**

- Query by ray, volume, class, key, material, connection. Show, hide, filter.
- Selection as data that is passed in. The old code assumed one, global.
- Camera and pictures of a view.

**The running game**

- Spawn, change, move and remove an entity, and in the map with the same call.
- Trigger, run a script, pause, step a frame, read state.
- Watch console and errors as data. Script breakpoints.

**For all of them**

- One step of undo per operation, recorded by it. Steps in a group. Merging
  while something is dragged.
- An error with a reason and a place, instead of silence or a message box.
- A notification of what changed, for views and for the preview.

## Data formats

What a read followed by a write does today.

| Format | Code | Lost |
| --- | --- | --- |
| `.map` | **today** `idlib/MapFile.cpp` | comments; key/values of patches (read, never written); the three numbers after each material; the last three of a `patchDef`; `brushDef` and `brushDef2` become `brushDef3`; one of two equal keys; spaces at the end of values; the spelling of numbers |
| `.map`, worldspawn keys | `idMapFile::Parse` | `removeEntities`, `overrideMaterial`, `forceEntityNames` and `moveFuncGroups` are carried out while reading. A save makes that permanent |
| `.map` through Radiant | `radiant/EditorMap.cpp` | also the order of entities and faces, precision of origins, entities without brushes |
| A decl in its file | **today** `framework/DeclManager.cpp` | nothing outside of it. Inside, whatever the generator drops |
| `.mtr` | `materialeditor/MaterialDoc.cpp` | comments, order, unknown keywords, repeated ones, expressions in numbers |
| `.prt` | **today** `framework/DeclParticle.cpp` | comments, order, digits after the third |
| `.af` | **today** `framework/DeclAF.cpp` | comments, order |
| `.def` | `decl/DialogEntityDefEditor.cpp` | comments, one of two equal keys |
| `.gui` | `guied/GEWorkspaceFile.cpp` | comments, includes, defines, order, repeated events, window types |
| `.pda` | `pda/DialogPDAEditor.cpp` | comments, the icon |

What lossless has to mean here:

- Unchanged parts keep their **bytes**: comments, spaces, order, spelling of
  numbers, line ends. A diff in Git then shows the edit and nothing else.
- Unknown keys and keywords survive. Mods have their own.
- Text is Latin-1 (decision 39).
- `#include`, `#define` and expressions stay, and a tool knows which values it
  cannot set by dragging.
- Compiled files (`.proc`, `.cm`, `.aas`) are outputs. Nobody edits them.

The engine's lexer doesn't stand in the way: `idLexer` can tell the white space
and the comments before a token (`GetLastWhiteSpace`), which the script editor
used. `idMapFile` keeps the order of entities and primitives, so a map document
can start from the same structure.

## Open questions

Decided since: 2 (decision 45), 3 (48), 4 (46) and 7 (47). The rest is for the
design of 3.1-3.4.

1. **One document for a map, or two?** `idMapFile` serves the compilers and the
   game, and is lossy on purpose in places. Either it becomes lossless, or the
   editor gets a document that the compilers don't know.
2. **Who owns the level while it is edited?** Radiant had a copy, the in-game
   tools had the live entities. If both exist, something has to keep them the
   same. If there is one, a paused game has to be a state that can be edited.
3. **How far does the live preview go without `dmap`?** Lights and entities can
   be live. Brushes need at least areas and portals for speed, and collision for
   playing.
4. **Where does the API live?** `idGameEdit` is in the game module, which a mod
   can replace. Decls and maps are in the engine. A CLI would like to edit a map
   without starting a game.
5. **Is the schema `editor_*`, or something new?** The keys exist and mods have
   them. They lack ranges, units, enumerations, and the fact that a key holds
   the name of an entity.
6. **What is a step of undo across files?** Renaming a material touches decls
   and maps. Undo in the old tools ended at one document.
7. **Do the edits of a person and an agent share a history?** The old tools knew
   one user. Selection and undo have to belong to somebody, or be passed in.
8. **How are the edits of the page saved?** The web build has no files of the
   user. The self-hosted editor (3.4) needs a server that writes, and with it
   the check that a file has not changed underneath.
9. **How does the page stop at a breakpoint?** It has one thread, and it can't
   wait (decision 20).
10. **Do we fix the live bugs found here now?** The region that overwrites a
    map, `saveLights` with its defaults, the exact type in `g_editEntityMode`,
    the flags of `CheckToolMode`. They are small, and agents will use these
    commands first.
