cmake_minimum_required( VERSION 3.28 )

project( sktech4 LANGUAGES C CXX )

# no C++ modules here, looking for them doubles the steps of a build
set( CMAKE_CXX_SCAN_FOR_MODULES OFF )

# the engine looks for the game modules next to its own executable
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR} )
set( CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR} )

set( SKTECH4_STATIC_GAME "" CACHE STRING
	"Game to link into the executables instead of loading it: base or d3xp" )
set_property( CACHE SKTECH4_STATIC_GAME PROPERTY STRINGS "" base d3xp )

option( SKTECH4_CLIENT "Build sktech4, the client with a window" ON )

if( EMSCRIPTEN AND NOT SKTECH4_STATIC_GAME )
	message( FATAL_ERROR "The web has no modules to load, "
		"set SKTECH4_STATIC_GAME to base or d3xp" )
endif()

include( cmake/webgpu.cmake )

set( SKTECH4_SANITIZE "" CACHE STRING
	"Sanitizers to build with, for example address,undefined" )

include( CMakeDependentOption )
cmake_dependent_option( SKTECH4_EDITOR "Build sktech4-editor" ON
	"SKTECH4_CLIENT;SKTECH4_WEBGPU;NOT EMSCRIPTEN" OFF )

if( EMSCRIPTEN )
	include( cmake/web.cmake )
endif()

include( cmake/options.cmake )
include( cmake/game.cmake )

add_subdirectory( external )
add_subdirectory( idlib )

# Every executable compiles the engine for itself: the dedicated server is
# a different build of it, not the same one with other libraries.
add_library( engine-sources INTERFACE )
target_link_libraries( engine-sources INTERFACE idlib stb miniz )

add_subdirectory( framework )
add_subdirectory( cm )
add_subdirectory( renderer )
add_subdirectory( sound )
add_subdirectory( ui )
add_subdirectory( tools )
add_subdirectory( edit )
add_subdirectory( toolkit )
add_subdirectory( game )
add_subdirectory( sys )
add_subdirectory( host )
add_subdirectory( preview )
add_subdirectory( editor )

# a program for the command line, which a page has no use for
if( NOT EMSCRIPTEN )
	add_subdirectory( cli )
endif()

include( CTest )
if( BUILD_TESTING )
	add_subdirectory( tests )
endif()
