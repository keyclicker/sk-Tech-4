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
- `idlib/BitMsg.cpp:247`, `:268`, `:289` `WriteDelta*Counter`: a change of
  only bit 0 is not sent, and a change of the top bit writes a length
  that does not fit, so the reader is out of step. The long one shifts by
  32 as well.
- `idlib/BitMsg.cpp:320` `WriteDeltaDict`: values are compared without
  case, `Foo` to `foo` is not sent.
- `idlib/BitMsg.h:155` `idBitMsg::Init` does not reset the position of the
  message, only `BeginWriting` does.
- `idlib/geometry/TraceModel.cpp:689` `SetupCone`: the tip is at x = y = 0,
  not above the center of the bounds.
- `idlib/geometry/TraceModel.cpp:1038` `idTraceModel::Rotate` leaves
  `offset` where it was.
- `idlib/MapFile.cpp:959` `NeedsReload` asks for the time of a file without
  its extension, so the answer is always yes.
- `idlib/Dict.cpp:277`: keys live in one pool without case, the first
  spelling in the process wins. Written files and `Checksum` depend on
  what ran before.
- `idlib/Parser.cpp:2002`: an `#elif` after an `#if` that was true is
  evaluated again, and both branches are read. The same for the `#else`
  after it.

## Containers

- `idlib/containers/List.h:445` `AssureSize( n )`: new elements of plain
  types are not initialized.
- `idlib/containers/List.h:533`: a list assigned to itself is empty.
- `idlib/containers/List.h:646`, `:679` `Append` and `Insert` of an
  element of the list itself read freed memory when the list grows.
- `idlib/containers/HashIndex.h:44` `idHashIndex` has `operator=` but no
  copy constructor: a copy frees the same memory twice. So do copies of
  `idStrPool`, `idLangDict` and `idPlaneSet`.
- `idlib/containers/HashTable.h:248` `GetIndex` accepts `index == Num()`.
- `idlib/containers/HashTable.h:376` `GetSpread` does not compile.
- `idlib/containers/StaticList.h:136` `DeleteContents` deletes every slot,
  also those never set.
- `idlib/containers/StaticList.h:191` `Size` counts the elements twice.
- `idlib/containers/VectorSet.h:69`: the default constructor leaves the
  bounds and the scale unset.
- `idlib/containers/VectorSet.h:224` `idVectorSubset::Clear`, and
  `Allocated` and `Size` at `:173`, do not compile.
- `idlib/containers/Queue.h:40`, `Stack.h:40`: the macros cast a pointer to
  `int`, no 64-bit compiler takes them. The templates work.
- `idlib/containers/BTree.h:308` `FindLargestSmallerEqual` gives null or
  the wrong element.

## Text

- `idlib/Str.cpp:249` `Filter`: what follows the last match is not looked
  at (**pinned**), and `?` can go past the end of the name.
- `idlib/Str.cpp:383` `CheckExtension` never compares the first character
  of the extension: `foo_tga` has the extension `.tga`.
- `idlib/Str.cpp:563` `Replace` of an empty string never ends.
- `idlib/Str.cpp:665` `StripQuotes` of a lone `"` moves memory with a length
  of -1.
- `idlib/Str.cpp:757`, `:965`: the extension of `a.b/c` is `b/c`.
- `idlib/Str.cpp:1000` `IsNumeric` says yes to an empty string
  (**pinned**) and to `-`.
- `idlib/Str.cpp:1465` `snPrintf` formats into 32000 bytes with no limit
  and returns `size` on overflow, `:1562` `va` the same into 16384.
- `idlib/Str.cpp:1676` `FormatNumber` does not group negative numbers.
- `idlib/Dict.cpp:476` `FindKeyIndex( "" )` is 0, not -1. `Set` with a null
  value crashes.
- `idlib/Base64.cpp:45` `Encode` counts the zero at the end in `len`,
  `:96` `Decode` gives a byte too many for a tail of 1 or 2 bytes.
  `Base64.h:97` leaks when the buffer is big enough.
- `idlib/CmdArgs.cpp:52` `Args` has no limit once it escapes, `:177`
  `AppendArg` does not check `MAX_COMMAND_ARGS`.
- `idlib/LangDict.cpp:116` `Save` does not escape quotes, `Load` leaks the
  file when it fails.

## Lexer, parser, maps

- `idlib/Lexer.cpp:287` `ReadWhiteSpace` skips the character right after
  `*/`.
- `idlib/Lexer.cpp:667`: `1.#INF`, `1.#IND` and `1.#NAN` are never seen as
  numbers.
- `idlib/Token.cpp:103`: a float above the range of an unsigned int is
  undefined behaviour. `:112`: a part of an IP address with more than 3
  digits never ends.
- `idlib/Parser.cpp:1676`, `:1684`: division by a float below 1 is a
  "divide by zero", the integer value is looked at.
- `idlib/Parser.cpp:2291` `$evalfloat` rounds to two digits.
- `idlib/Parser.cpp:2946` `GetStringFromMarker` writes into the source,
  which may be a constant.
- `idlib/Parser.cpp:625` `AddBuiltinDefines` before a source is loaded
  crashes.
- `idlib/MapFile.cpp:409`: shift, rotation and scale of Quake 3 brushes are
  dropped.

## Math

- `idlib/BitMsg.cpp:112` `WriteBits` with 31 bits overflows an int in its
  range check.
- `idlib/math/Random.h:141` `idRandom2::RandomInt( max )` shifts by a
  negative count from 65536 up.
- `idlib/math/Math.h:699` `BitsForInteger( 0 )` is -126.
- `idlib/math/Vector.cpp:163` `ToPolar` gives degrees, `Vector.h:1978`
  `idPolar3::ToVec3` wants radians.
- `idlib/math/Vector.h:1435` `idVecX` and `Matrix.h:1814` `idMatX` have no
  copy constructor: a copy frees the same memory twice.
- `idlib/math/Matrix.cpp:539`, `:564` `InertiaTranslate`: the sign is the
  opposite of the parallel axis theorem.
- `idlib/math/Matrix.cpp:4832` `QR_MultiplyFactors` reads R from the wrong
  triangle, `:5262` `SVD_MultiplyFactors` scales with `w[r]` instead of
  `w[j]`. Neither gives the matrix back.
- `idlib/math/Matrix.cpp:5394` `Cholesky_UpdateRowColumn` reads the upper
  triangle, which `Cholesky_Factor` leaves as it was. `:5622`
  `Cholesky_UpdateDecrement` fails for the same reason.
- `idlib/math/Ode.cpp:257` `idODE_RK4Adaptive` starts its second half step
  from the first state, so it goes half as far as it should.
- `idlib/math/Curve.h:1104` `idCurve_NaturalCubicSpline` takes the
  coefficients of the wrong interval, those of the last point are not
  set, and `SetupClosed` at `:1295` solves a matrix it never cleared.
- `idlib/math/Curve.h:1707`: `idCurve_KochanekBartelsSpline` reads the
  tension of a knot that is not there, up to the first knot and after the
  last.

## Volumes and geometry

- `idlib/bv/Frustum.h:200` `GetCenter` forgets the near distance,
  `Frustum.cpp:1494` `ToPlanes` the origin and the far distance.
- `idlib/bv/Sphere.h:195` `AddSphere` ignores a sphere that touches, and
  moves the center too little.
- `idlib/bv/Box.cpp:719`-`:753`: `FromPointTranslation` and the three after
  it are empty.
- `idlib/geometry/Winding.h:171`: the copy constructor reads its own size
  and pointer before they are set. `:249` `Clear` leaves the size, the next
  point is written to null.
- `idlib/geometry/Winding2D.cpp:232`, `:244`, `:342`: a cut along an axis has
  the wrong sign. `:400` `GetArea` is negative for the order that all the
  others need (**pinned**).
- `idlib/geometry/Surface.cpp:676` `IsPolytope` is false for the polytopes
  that idlib makes: they face the other way.
- `idlib/geometry/Surface.cpp:776` `LineIntersection` from inside a surface
  misses if a side behind the start is closer.
- `idlib/geometry/Surface_Polytope.cpp:241`-`:265`: the dodecahedron,
  icosahedron, cylinder and cone are empty. `:273`
  `SplitPolytope` closes the halves the wrong way around, and leaks.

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
  `guis/map/loading.gui` or `guis/msg.gui` is a null pointer. So are the
  multiplayer ones in `game/MultiplayerGame.cpp:165`-`:175`.
- `renderer/gl/draw_arb2.cpp:103` `RB_ARB2_DrawInteraction`: a light material
  without a falloff image crashes when it is bound.
- `renderer/Image_process.cpp` `R_SetAlphaNormalDivergence`: integer
  division, a normal has only -1, 0 and 1 in it. Nobody calls it.
- `idlib/Lexer.cpp` `ReadPunctuation`: a character above 127 outside of a
  string or a comment is a negative index, out of the table.
- `framework/async/ServerScan.cpp` `InfoResponse`: addresses are compared
  with `memcmp`, padding included, so a server may be listed twice.
- `renderer/Model.cpp` `ConvertASEToModelSurfaces`: `web-debug` traps with
  an alignment fault in the demo map (`web-map`).
- After `Sys_Error` the destructors of static strings use the string pool
  that is already gone.

## Game

"Expansion" is what only `d3xp` compiles, under `_D3XP`.

- `game/Grabber.cpp:133` `idGrabber::Restore` (expansion) spawns its beams, then reads
  the saved ones: two more entities after every load. **Pinned**
- `game/Weapon.cpp` `~idWeapon` (expansion) uses the beams of the grabber,
  which are gone or half restored if loading ends in an error: a crash
  instead of the menu. Only a damaged save gets there.
- After a load the random numbers do not go on where the save was, but
  three later. Not traced. **Pinned**
- The simulation is not the same with another C library. `idlib/math/Math.h`
  calls its `atan2f` and the like, musl rounds 16% of those differently
  than glibc. `game/ai/AI.cpp:4812` compares such angles exactly and draws
  a random number if they differ, from there on everything drifts. A page
  and a native server predict differently, so may two versions of glibc.
- `game/Moveable.cpp` `idMoveable::EnableDamage`, base game: a duration ends
  with the same state it began with. The expansion has it fixed. **Pinned**
- `game/ai/AAS_routing.cpp` `RemoveObstacle`: a handle is an index, and
  removing an obstacle moves the later ones down. With several
  `func_aas_obstacle` in a map the next one switched off can be the wrong
  one. A fix changes where monsters walk.
- `game/physics/Clip.cpp` `TestHugeTranslation`, expansion: a move that is too
  long hits entity 0, a player, instead of the world. **Pinned**
- `game/PlayerIcon.cpp`, base game: a spectator has a chat or lag icon in the
  air. The expansion has it fixed.
- `game/GameEdit.cpp` `GetBindJoint()`, and in the base game
  `game/Weapon.cpp` `barrelJointView`: the test is true for "no joint",
  which is -1, and false for the first joint.
- `game/Player.cpp:4025`: a player without any weapon hits the assert.
- `game/script/Script_Interpreter.cpp` `OP_UMOD_F`: `a %= 0` gives the
  divisor, `a % 0` gives `a`. **Pinned**
- `game/script/Script_Interpreter.h` `GetScriptObject`: an entity whose
  script object has no variables passes for one without an object, calls of
  its functions do nothing. **Pinned**
