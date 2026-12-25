# Tests that need no game data

add_executable( sktech4-tests
	Test.cpp
	TestMain.cpp
	TestSystem.cpp
	files_test.cpp
	idlib_test.cpp
	idlib/bounds_test.cpp
	idlib/containers_test.cpp
	idlib/curves_test.cpp
	idlib/geometry_test.cpp
	idlib/mapfile_test.cpp
	idlib/math_test.cpp
	idlib/matrix_test.cpp
	idlib/message_test.cpp
	idlib/parser_test.cpp
	idlib/simd_test.cpp
	idlib/strings_test.cpp
	../framework/Compressor.cpp
	../framework/File.cpp
	../framework/Unzip.cpp
)
target_link_libraries( sktech4-tests PRIVATE idlib miniz stb )

foreach( group heap containers strings parser mapfile message math matrix
		curves simd bounds geometry files )
	add_test( NAME ${group} COMMAND sktech4-tests ${group}. )
endforeach()

# With sanitizers a module takes typeinfo from the engine and doesn't load
# alone. The golden tests load both there.
if( NOT SKTECH4_STATIC_GAME AND NOT SKTECH4_SANITIZE )
	add_executable( sktech4-module-test module_test.cpp )
	target_link_libraries( sktech4-module-test PRIVATE
		sktech4-options ${CMAKE_DL_LIBS} )

	foreach( game base d3xp )
		add_test( NAME module-${game}
			COMMAND sktech4-module-test $<TARGET_FILE:${game}> )
	endforeach()
endif()

add_subdirectory( edit )
add_subdirectory( editor )
add_subdirectory( golden )
add_subdirectory( toolkit )

find_package( Python3 COMPONENTS Interpreter )

if( Python3_FOUND )
	add_test( NAME seam
		COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/check_seam.py )

	if( NOT EMSCRIPTEN )
		add_subdirectory( cli )
	endif()

	if( NOT SKTECH4_STATIC_GAME )
		add_subdirectory( ${PROJECT_SOURCE_DIR}/samples/dapple/tests dapple )
	endif()
endif()

# builds tools for this machine, and tests that start them
if( NOT EMSCRIPTEN )
	add_subdirectory( arb )
endif()

# in Node, without a page around it
if( EMSCRIPTEN )
	add_test( NAME web-map
		COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
			${CMAKE_CURRENT_SOURCE_DIR}/web/map_test.mjs
			$<TARGET_FILE:sktech4-headless> )
	set_tests_properties( web-map PROPERTIES SKIP_RETURN_CODE 77 )
endif()

# in a browser
if( EMSCRIPTEN AND SKTECH4_CLIENT )
	add_test( NAME web-page
		COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
			${CMAKE_CURRENT_SOURCE_DIR}/web/page_test.mjs
			$<TARGET_FILE_DIR:sktech4> )
	set_tests_properties( web-page PROPERTIES SKIP_RETURN_CODE 77 )
endif()

if( EMSCRIPTEN AND TARGET sktech4-toolkit )
	add_test( NAME web-toolkit
		COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
			${CMAKE_CURRENT_SOURCE_DIR}/web/toolkit_test.mjs
			$<TARGET_FILE_DIR:sktech4-toolkit> )
	set_tests_properties( web-toolkit PROPERTIES SKIP_RETURN_CODE 77 )
endif()

if( EMSCRIPTEN AND TARGET sktech4-editor )
	add_test( NAME web-editor
		COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
			${CMAKE_CURRENT_SOURCE_DIR}/web/editor_test.mjs
			$<TARGET_FILE_DIR:sktech4-editor> )
	set_tests_properties( web-editor PROPERTIES SKIP_RETURN_CODE 77 )
endif()

# the server of the editor, without a browser
if( EMSCRIPTEN )
	set( node ${CMAKE_CROSSCOMPILING_EMULATOR} )
else()
	find_program( SKTECH4_NODE node )
	set( node ${SKTECH4_NODE} )
endif()

if( node )
	add_test( NAME web-server
		COMMAND ${node} --test
			${CMAKE_CURRENT_SOURCE_DIR}/web/server_test.mjs )
endif()
