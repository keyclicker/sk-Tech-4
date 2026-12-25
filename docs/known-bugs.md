# Known bugs

Found while the tests of plan item 2.3 were written. What is still here at
the end of stage 2 stays for the reason it gives: a fix would change what
existing content, saves or mods do. Fix one, take it off this list. Lines
are of commit `76a694f`.

**Pinned**: a test expects the behaviour of today, because saves, demos,
the network, maps or mods may depend on it. A fix has to look at that
first. The rest nobody can depend on, or nobody calls.

## Worth a look first

These have callers in the game or the engine.

- `idlib/math/Vector.h:744` `idVec3::OrthogonalBasis`: for a vector
  steeper than 0.7 in z, `left` has the wrong sign in y and z and is not
  orthogonal. Joints of ragdolls and parallel lights use it. It stays until
  the stage 2 tag: a fix moves ragdolls, and the content was tuned with the
  bug (decision 35). **Pinned**
- `idlib/geometry/TraceModel.cpp` `SetupCone`: the tip is at x = y = 0,
  not above the center of the bounds. It stays until somebody checks the
  ragdolls and items of real content: their cones would change shape.

## Text

- `idlib/Str.cpp` `Filter`: what follows the last match is not looked at,
  `r_mode` finds `r_modeSwitch`. It stays: that is how `listCvars` and
  `listCmds` complete a name. **Pinned**
- `idlib/Str.cpp` `IsNumeric` says yes to an empty string. It stays, some
  callers ask before they know if there is a value. **Pinned**

## Lexer, parser, maps

- `idlib/Lexer.cpp` `ReadWhiteSpace`: a `/` right after `*/` is a part of
  the comment. It stays: banners in GUIs and materials of the game end with
  `*****//`.
- `idlib/Parser.cpp` `$evalfloat`: the text of the token has two digits. It
  stays, GUIs show it. The value of the token has all of them.
- `idlib/MapFile.cpp` `ParseQ3`: shift, rotation and scale of Quake 3
  brushes are dropped. It stays: they are in texels, and idlib does not know
  the size of a texture.

## Engine and tools

- `cm/CollisionModel_trace.cpp` `TraceThroughModel`: a rotation is meant to
  go through the BSP tree in short straight steps, but the division for
  their number is upside down: it is always one step from start to end, and
  a wide rotation misses what is off that line. It stays: doors and ragdolls
  of existing maps would hit what they turn through today. **Pinned**
- `idlib/MapFile.cpp` `GetGeometryCRC`: the numbers of all planes are put
  together with XOR, so two that are the same cancel out. For a room that is
  the same in all directions it is 0 for every size, and 0 means "don't
  compare": a game that loads a map which wasn't compiled again keeps the old
  `.cm`, with the old walls. `dmap` doesn't ask, it always makes a new one. A
  fix makes every `.cm` out of date once, also those of id's levels.
- `tools/compilers/dmap/tritjunction.cpp` `HashStaticModels`: the world is
  joined with every third vertex of a static model, not with all.
  **Pinned**: maps would come out different.
- `tools/compilers/dmap/usurface.cpp` `TexVecForTri` takes the offset of the
  second texture vector along the first one. Triangles of a patch that could
  be one group are two. **Pinned** as above.
- `tools/compilers/aas/AASReach.cpp`: a jump out of the water has the edge of
  the floor below. **Pinned** as above.
- `renderer/Image_init.cpp` `R_FogImage`: the corners of the fog image wrap
  from opaque to clear. Stays, it is the picture id shipped.
- `renderer/tr_deform.cpp` `R_TubeDeform`: a surface of more than one quad
  reads the indexes of the wrong quad, `deform tube` draws the first one right
  only. It stays: such a surface in real content would look different.
- `renderer/tr_subview.cpp`: seen in a mirror, an x-ray surface is culled the
  wrong way, and a remote camera is cut by the mirror's plane. One triangle
  that faces away hides a whole curved mirror. They stay: id's content was
  made to look right with them.
- `renderer/tr_guisurf.cpp`: a gui in a gui ends the drawing of the outer one.
  It stays, content that has one was built around it.
- `renderer/gl/MegaTexture.cpp` `GenerateMegaMipMaps`: the last column and row
  of an odd size take a wrong tile. It stays: no known content has one.

## Game

"Expansion" is what only `d3xp` compiles, under `_D3XP`.

- `game/physics/Physics_AF.cpp`: the constraints of a ragdoll do not save the
  forces of the last step (`lm`), and joint friction is a share of those. A
  ragdoll in motion goes on slightly differently after a load. The save
  format has to change for it.
- `game/AFEntity.cpp` `idAFEntity_VehicleSimple` adds its suspension to the
  physics only when it spawns, so a save with one does not load. It stays:
  nothing uses the class, so there is no content to check a fix with.
- `game/ai/AAS_routing.cpp` `RemoveObstacle`: a handle is an index, and
  removing an obstacle moves the later ones down. With several
  `func_aas_obstacle` in a map the next one switched off can be the wrong
  one. A fix changes where monsters walk.
- `game/physics/Clip.cpp` `TestHugeTranslation`, expansion: a move that is too
  long hits entity 0, a player, instead of the world. It stays, what is hit
  is a part of the simulation. **Pinned**
- `game/Projectile.cpp` `idBFGProjectile::Think`: all beams share one timer, so
  only the first target is hurt until the ball explodes. It stays, it is how
  strong the weapon is.
- `game/Moveable.cpp` `idMoveable::EnableDamage`, base game: an object that was
  thrown never stops doing damage, it should after 2.5 s. The expansion has it
  fixed. It stays, what hurts a player is a part of the game. **Pinned**
- `game/AF.cpp` `idAF::Load` compares the types of two enums that are not
  the same, so it deletes every slider and spring of an articulated figure
  that it has just made. A fix changes how figures with those move.
- `game/Target.cpp` `idTarget_FadeSoundClass`, expansion: the volume is
  restored for class 0, not for the `fadeClass` that was faded. It stays:
  maps of the expansion would sound different.
- Expansion: ammo leaves the inventory when it goes into the clip, two
  places still count it twice. `idPlayer::DropWeapon` keeps the grenades
  when as many are left as are in the clip, and `idWeapon::Event_UseAmmo`
  takes from both. It stays: a fix changes how much ammo a player has.
- `game/Entity.cpp` `UpdatePVSAreas`, expansion: a model in too many areas is
  put at its origin, the base game takes the center of its bounds. It stays:
  a fix changes which monsters are awake.
- `game/script/Script_Interpreter.cpp` `OP_UMOD_F`: `a %= 0` gives the
  divisor, `a % 0` gives `a`. It stays, scripts of mods may count on it.
  **Pinned**
- `game/script/Script_Interpreter.h` `GetScriptObject`: an entity whose
  script object has no variables passes for one without an object, calls of
  its functions do nothing. It stays: they would start to run. **Pinned**
