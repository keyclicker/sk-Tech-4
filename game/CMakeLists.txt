# Doom 3 game code, compiled twice: into base, and with _D3XP into d3xp, the
# Resurrection of Evil expansion

set( game_sources
	Actor.cpp
	AF.cpp
	AFEntity.cpp
	BrittleFracture.cpp
	Camera.cpp
	Entity.cpp
	Fx.cpp
	Game_local.cpp
	Game_network.cpp
	GameEdit.cpp
	IK.cpp
	Item.cpp
	Light.cpp
	Misc.cpp
	Moveable.cpp
	Mover.cpp
	MultiplayerGame.cpp
	Player.cpp
	PlayerIcon.cpp
	PlayerView.cpp
	Projectile.cpp
	Pvs.cpp
	SecurityCamera.cpp
	SmokeParticles.cpp
	Sound.cpp
	Target.cpp
	Trigger.cpp
	Weapon.cpp
	WorldSpawn.cpp
	ai/AAS.cpp
	ai/AAS_debug.cpp
	ai/AAS_pathing.cpp
	ai/AAS_routing.cpp
	ai/AI.cpp
	ai/AI_events.cpp
	ai/AI_pathing.cpp
	ai/AI_Vagary.cpp
	anim/Anim.cpp
	anim/Anim_Blend.cpp
	anim/Anim_Testmodel.cpp
	gamesys/Class.cpp
	gamesys/DebugGraph.cpp
	gamesys/Event.cpp
	gamesys/SaveGame.cpp
	gamesys/StateDump.cpp
	gamesys/SysCmds.cpp
	gamesys/SysCvar.cpp
	physics/Clip.cpp
	physics/Force.cpp
	physics/Force_Constant.cpp
	physics/Force_Drag.cpp
	physics/Force_Field.cpp
	physics/Force_Spring.cpp
	physics/Physics.cpp
	physics/Physics_Actor.cpp
	physics/Physics_AF.cpp
	physics/Physics_Base.cpp
	physics/Physics_Monster.cpp
	physics/Physics_Parametric.cpp
	physics/Physics_Player.cpp
	physics/Physics_RigidBody.cpp
	physics/Physics_Static.cpp
	physics/Physics_StaticMulti.cpp
	physics/Push.cpp
	script/Script_Compiler.cpp
	script/Script_Interpreter.cpp
	script/Script_Program.cpp
	script/Script_Thread.cpp
)

# These directories are clean, so they get back the warnings that
# cmake/options.cmake turns off. New ones show up in the build
set( clean_sources ${game_sources} physics/Force_Grab.cpp )
list( FILTER clean_sources INCLUDE REGEX "^(ai|anim|gamesys|physics|script)/" )
set_property( SOURCE ${clean_sources} APPEND PROPERTY COMPILE_OPTIONS
	-Wswitch
	-Wsign-compare
	-Wdeprecated-enum-float-conversion
	-Wunused-variable
	-Wunused-but-set-variable
	-Wunused-function
	$<$<CXX_COMPILER_ID:Clang>:-Wunused-private-field>
)

sktech4_add_game( base ${game_sources} )

sktech4_add_game( d3xp ${game_sources}
	Grabber.cpp
	physics/Force_Grab.cpp
)
if( TARGET d3xp )
	target_compile_definitions( d3xp PRIVATE _D3XP )
endif()

# These files are clean of what cmake/options.cmake still turns off
set( clean_sources ${game_sources} Grabber.cpp )
list( FILTER clean_sources EXCLUDE REGEX "/" )
set_source_files_properties( ${clean_sources} PROPERTIES COMPILE_OPTIONS
	"-Wswitch;-Wsign-compare;-Wdeprecated-enum-float-conversion;-Wunused-variable;-Wunused-but-set-variable;-Wunused-function;$<$<CXX_COMPILER_ID:GNU>:-Wclass-memaccess>;$<$<CXX_COMPILER_ID:Clang>:-Wnontrivial-memcall>;$<$<CXX_COMPILER_ID:Clang>:-Wunused-private-field>" )
