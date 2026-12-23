target_sources( engine-sources INTERFACE
	sys_local.cpp

	linux/main.cpp
	linux/stack.cpp

	posix/posix_input.cpp
	posix/posix_main.cpp
	posix/posix_net.cpp
	posix/posix_signal.cpp
	posix/posix_threads.cpp
)

if( NOT SKTECH4_STATIC_GAME )
	target_compile_definitions( engine-sources INTERFACE __DOOM_DLL__ )
endif()

target_link_libraries( engine-sources INTERFACE ${CMAKE_DL_LIBS} )

# dedicated server
add_executable( sktech4ded null/null_platform.cpp )
target_compile_definitions( sktech4ded PRIVATE ID_DEDICATED )
target_link_libraries( sktech4ded PRIVATE engine-sources )

# the client without a window, input or sound: single player maps, map
# compilers and tests on machines with no display
add_executable( sktech4-headless null/null_platform.cpp )
target_link_libraries( sktech4-headless PRIVATE engine-sources )
