# Compiler settings for all of the engine's own code, as the target
# sktech4-options.

add_library( sktech4-options INTERFACE )

target_compile_features( sktech4-options INTERFACE cxx_std_23 )

target_compile_definitions( sktech4-options INTERFACE
	$<$<CONFIG:Debug>:_DEBUG>
)

# -ffp-contract=off: no fused multiply-add, the same results on every CPU
target_compile_options( sktech4-options INTERFACE
	-ffp-contract=off
	-fvisibility=hidden
)

# GCC has all of these in -Wall
target_compile_options( sktech4-options INTERFACE
	-Wall
	-Wsign-compare
	$<$<CXX_COMPILER_ID:Clang>:-Wnontrivial-memcall>
)

set_property( TARGET sktech4-options
	PROPERTY INTERFACE_POSITION_INDEPENDENT_CODE ON )

# Applied to the third-party code as well
if( SKTECH4_SANITIZE )
	add_compile_options(
		-fsanitize=${SKTECH4_SANITIZE}
		-fno-omit-frame-pointer
	)
	add_link_options( -fsanitize=${SKTECH4_SANITIZE} )

	# The vptr check compares the typeinfo of a class by its address, so the
	# engine and a game module have to share one. An executable exports its
	# typeinfo, but not its vtables: a module has its own idlib behind those.
	# GCC can't make types visible alone.
	if( SKTECH4_SANITIZE MATCHES "undefined" )
		if( CMAKE_CXX_COMPILER_ID STREQUAL "Clang" )
			add_compile_options(
				-fsanitize=vptr
				"$<$<COMPILE_LANGUAGE:CXX>:SHELL:-Xclang -ftype-visibility=default>"
			)
			add_link_options(
				-fsanitize=vptr
				LINKER:--dynamic-list=${CMAKE_CURRENT_LIST_DIR}/typeinfo.syms
			)
		else()
			add_compile_options( -fno-sanitize=vptr )
		endif()
	endif()
endif()
