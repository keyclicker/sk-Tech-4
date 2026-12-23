# Known bugs

Found while the tests of plan item 2.3 were written, and left alone:
the original behaviour wins until stage 2 gets to a module. Fix one, take
it off this list. Lines are of commit `76a694f`.

**Pinned**: a test expects the behaviour of today, because saves, demos,
the network, maps or mods may depend on it. A fix has to look at that
first. The rest nobody can depend on, or nobody calls.

## Worth a look first

These have callers in the game or the engine.

- `idlib/math/Vector.h:744` `idVec3::OrthogonalBasis`: for a vector
  steeper than 0.7 in z, `left` has the wrong sign in y and z and is not
  orthogonal. Joints of ragdolls and parallel lights use it. **Pinned**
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
- `idlib/Parser.cpp`: two defines that stand for each other never end.
- `idlib/MapFile.cpp` `ParseQ3`: shift, rotation and scale of Quake 3
  brushes are dropped. It stays: they are in texels, and idlib does not know
  the size of a texture.

## Engine and tools

- `tools/compilers/aas/AASFile_optimize.cpp:68`, `:71`: the first edge and
  the first face of an `.aas` are whatever was in memory. The golden test
  leaves those two lines out.
- `tools/compilers/dmap/optimize.cpp:474`: edges of the same length are
  tried in the order `qsort` leaves them in, which is up to the C library.
  The web compiles a map to another `.proc`. `shadowopt3.cpp:495` is alike.
- `renderer/Image_init.cpp:735`: the fog image converts up to 366 to a
  byte, undefined.
- `framework/Session.cpp:907`, `:1335`, `:2362`: a missing
  `guis/map/loading.gui` or `guis/msg.gui` is a null pointer.
- `framework/Session_menu.cpp` `idSessionLocal::MessageBox`: saving while
  the player is dead reads freed memory, seen by AddressSanitizer.
- `renderer/gl/draw_arb2.cpp:103` `RB_ARB2_DrawInteraction`: a light material
  without a falloff image crashes when it is bound.
- `renderer/Image_process.cpp` `R_SetAlphaNormalDivergence`: integer
  division, a normal has only -1, 0 and 1 in it. Nobody calls it.
- `framework/async/ServerScan.cpp` `InfoResponse`: addresses are compared
  with `memcmp`, padding included, so a server may be listed twice.
- `renderer/Model.cpp` `ConvertASEToModelSurfaces`: `web-debug` traps with
  an alignment fault in the demo map (`web-map`).

## Game

"Expansion" is what only `d3xp` compiles, under `_D3XP`.

- `game/physics/Physics_AF.cpp`: the constraints of a ragdoll do not save the
  forces of the last step (`lm`), and joint friction is a share of those. A
  ragdoll in motion goes on slightly differently after a load. The save
  format has to change for it.
- `game/AFEntity.cpp` `idAFEntity_VehicleSimple` adds its suspension to the
  physics only when it spawns, so a save with one does not load. Nothing
  uses the class.
- The simulation is not the same with another C library. `idlib/math/Math.h`
  calls its `atan2f` and the like, musl rounds 16% of those differently
  than glibc. `game/ai/AI.cpp:4812` compares such angles exactly and draws
  a random number if they differ, from there on everything drifts. A page
  and a native server predict differently, so may two versions of glibc.
- `game/ai/AAS_routing.cpp` `RemoveObstacle`: a handle is an index, and
  removing an obstacle moves the later ones down. With several
  `func_aas_obstacle` in a map the next one switched off can be the wrong
  one. A fix changes where monsters walk.
- `game/physics/Clip.cpp` `TestHugeTranslation`, expansion: a move that is too
  long hits entity 0, a player, instead of the world. **Pinned**
- `game/AF.cpp` `idAF::Load` compares the types of two enums that are not
  the same, so it deletes every slider and spring of an articulated figure
  that it has just made. A fix changes how figures with those move.
- `game/Target.cpp` `idTarget_FadeSoundClass`, expansion: the volume is
  restored for class 0, not for the `fadeClass` that was faded.
- Expansion: ammo leaves the inventory when it goes into the clip, two
  places still count it twice. `idPlayer::DropWeapon` keeps the grenades
  when as many are left as are in the clip, and `idWeapon::Event_UseAmmo`
  takes from both.
- `game/Entity.cpp` `UpdatePVSAreas`, expansion: a model in too many areas is
  put at its origin, the base game takes the center of its bounds.
- `game/script/Script_Interpreter.cpp` `OP_UMOD_F`: `a %= 0` gives the
  divisor, `a % 0` gives `a`. **Pinned**
- `game/script/Script_Interpreter.h` `GetScriptObject`: an entity whose
  script object has no variables passes for one without an object, calls of
  its functions do nothing. **Pinned**
