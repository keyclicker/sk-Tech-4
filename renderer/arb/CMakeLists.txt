# ARB program to WGSL translator. Needs nothing but the standard library.
#
# Alone:			cmake -S renderer/arb -B build && ctest --test-dir build
# In the engine:	add_subdirectory( renderer/arb )

cmake_minimum_required( VERSION 3.25 )
project( arb-wgsl LANGUAGES CXX )

add_library( arb-wgsl STATIC
	ArbLexer.cpp
	ArbParser.cpp
	ArbTranslator.cpp
	WgslEmitter.cpp
)

target_include_directories( arb-wgsl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} )
target_compile_features( arb-wgsl PUBLIC cxx_std_23 )

if( PROJECT_IS_TOP_LEVEL )
	include( CTest )

	if( BUILD_TESTING )
		add_subdirectory( ../../tests/arb tests )
	endif()
endif()
