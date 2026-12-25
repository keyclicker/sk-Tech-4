add_subdirectory( game )

if( EMSCRIPTEN AND SKTECH4_STATIC_GAME STREQUAL dapple )
	add_subdirectory( page )
endif()
