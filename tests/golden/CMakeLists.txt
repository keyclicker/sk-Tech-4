# Tests of the whole engine, with the game and maps of tests/data
#
# They run in the headless client. Its objects are linked again rather than
# compiled again, without the main() of the engine.

add_executable( sktech4-golden
	Golden.cpp
	cinematic_test.cpp
	cm_test.cpp
	console_test.cpp
	decl_test.cpp
	files_test.cpp
	game_test.cpp
	gui_test.cpp
	gui_windows_test.cpp
	image_test.cpp
	map_test.cpp
	model_test.cpp
	renderbump_test.cpp
	roq_test.cpp
	save_test.cpp
	script_test.cpp
	sound_test.cpp
	world_test.cpp
	../Test.cpp
)
target_sources( sktech4-golden PRIVATE $<FILTER:
	$<TARGET_OBJECTS:sktech4-headless>,EXCLUDE,entry.cpp> )
target_link_libraries( sktech4-golden PRIVATE idlib stb miniz ${CMAKE_DL_LIBS} )
target_compile_definitions( sktech4-golden PRIVATE
	GOLDEN_DATA="${PROJECT_SOURCE_DIR}/tests/data"
	GOLDEN_EXPECTED="${CMAKE_CURRENT_SOURCE_DIR}/expected" )

# the game: linked in, or modules next to the executable
if( SKTECH4_STATIC_GAME )
	set( games ${SKTECH4_STATIC_GAME} )
	target_sources( sktech4-golden PRIVATE $<TARGET_OBJECTS:${games}> )
else()
	set( games base d3xp )
	add_dependencies( sktech4-golden ${games} )
endif()

# it plays both ends of a connection
if( NOT EMSCRIPTEN )
	target_sources( sktech4-golden PRIVATE network_test.cpp )
endif()

# in Node, with the files of the machine
if( EMSCRIPTEN )
	sktech4_web_engine( sktech4-golden )
	target_link_options( sktech4-golden PRIVATE
		-sENVIRONMENT=node
		-sNODERAWFS
	)
endif()

# sktech4_add_golden_test( <group> <game> )
function( sktech4_add_golden_test group game )
	add_test( NAME golden-${group}-${game}
		COMMAND sktech4-golden ${group}. ${game} )

	# The compilers do things the sanitizer rightly reports, docs/known-bugs.md
	# has them. It prints them and goes on. The game and its scripts have to
	# be clean. Leaks at exit are not what this is about.
	if( group MATCHES "script|save|game|sound" )
		set( ubsan "halt_on_error=1:print_stacktrace=1" )
	else()
		set( ubsan "halt_on_error=0:print_stacktrace=0" )
	endif()
	set_tests_properties( golden-${group}-${game} PROPERTIES ENVIRONMENT
		"UBSAN_OPTIONS=${ubsan};ASAN_OPTIONS=detect_leaks=0" )
endfunction()

list( GET games 0 first_game )

# plays a map, and the game leaves some memory behind
sktech4_add_golden_test( cm ${first_game} )

foreach( group
	cinematic console decl files gui image map model renderbump roq sound world
)
	sktech4_add_golden_test( ${group} ${first_game} )

	# with no map loaded, nothing leaks
	set_property( TEST golden-${group}-${first_game}
		PROPERTY ENVIRONMENT_MODIFICATION ASAN_OPTIONS=set:detect_leaks=1 )
endforeach()

# what the game modules have a copy of each
set( game_groups script save game )
if( NOT EMSCRIPTEN )
	list( APPEND game_groups network )
endif()
foreach( group ${game_groups} )
	foreach( game ${games} )
		sktech4_add_golden_test( ${group} ${game} )
	endforeach()
endforeach()
