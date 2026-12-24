# Compiler settings for all of the engine's own code, as the target
# sktech4-options.

add_library( sktech4-options INTERFACE )

target_compile_features( sktech4-options INTERFACE cxx_std_23 )

target_compile_definitions( sktech4-options INTERFACE
	$<$<CONFIG:Debug>:_DEBUG>
)

# -fno-strict-aliasing: the code reads floats as ints and casts between
# unrelated structs all over the place
# -ffp-contract=off: no fused multiply-add, the same results on every CPU
target_compile_options( sktech4-options INTERFACE
	-fno-strict-aliasing
	-ffp-contract=off
	-fvisibility=hidden
)

target_compile_options( sktech4-options INTERFACE -Wall )

# Habits of the original code, each a few dozen places or more. A module
# without them sets SKTECH4_ALL_WARNINGS on its target
set( old_habits
	# structs with vectors in them are cleared with memset
	$<$<CXX_COMPILER_ID:GNU>:-Wno-class-memaccess>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-nontrivial-memcall>

	# a switch handles the values it cares about
	-Wno-switch

	# ints for sizes, enums among floats
	-Wno-sign-compare
	-Wno-deprecated-enum-float-conversion

	# leftovers of debugging
	-Wno-unused-variable
	-Wno-unused-but-set-variable
	-Wno-unused-function
	$<$<CXX_COMPILER_ID:Clang>:-Wno-unused-private-field>
)
target_compile_options( sktech4-options INTERFACE
	"$<$<NOT:$<BOOL:$<TARGET_PROPERTY:SKTECH4_ALL_WARNINGS>>>:${old_habits}>" )

# Gives them back to the sources of a clean directory, see sys/CMakeLists.txt
string( REPLACE "-Wno-" "-W" all_warnings "${old_habits}" )

set_property( TARGET sktech4-options
	PROPERTY INTERFACE_POSITION_INDEPENDENT_CODE ON )

# Applied to the third-party code as well. The vptr check can't see through
# the module boundary: the engine has no typeinfo for the game's classes.
# The null check trips on every vertex buffer offset in the OpenGL backend
if( SKTECH4_SANITIZE )
	add_compile_options(
		-fsanitize=${SKTECH4_SANITIZE}
		-fno-sanitize=vptr,null
		-fno-omit-frame-pointer
	)
	add_link_options( -fsanitize=${SKTECH4_SANITIZE} -fno-sanitize=vptr,null )
endif()
