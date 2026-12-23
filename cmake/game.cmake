# sktech4_add_game( <name> <sources>... )
#
# Add a game module: <name>.so, which the engine loads at run time, or,
# for SKTECH4_STATIC_GAME, objects to link into the executables.
function( sktech4_add_game name )
	if( SKTECH4_STATIC_GAME STREQUAL name )
		add_library( ${name} OBJECT ${ARGN} )
		target_link_libraries( engine-sources INTERFACE ${name} )
		target_sources( engine-sources INTERFACE $<TARGET_OBJECTS:${name}> )
	elseif( SKTECH4_STATIC_GAME )
		return()
	else()
		add_library( ${name} MODULE ${ARGN} )
		set_target_properties( ${name} PROPERTIES PREFIX "" )
		target_compile_definitions( ${name} PRIVATE GAME_DLL )
	endif()

	target_link_libraries( ${name} PRIVATE idlib )
endfunction()
