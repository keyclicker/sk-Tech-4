target_sources( engine-sources INTERFACE
	sys_events.cpp
	sys_local.cpp

	linux/stack.cpp

	posix/posix_main.cpp
	posix/posix_signal.cpp
)

if( EMSCRIPTEN )
	target_sources( engine-sources INTERFACE
		web/web_entry.cpp
		web/web_main.cpp
		web/web_net.cpp
		web/web_threads.cpp
	)
else()
	target_sources( engine-sources INTERFACE
		linux/entry.cpp
		linux/main.cpp

		posix/posix_net.cpp
		posix/posix_terminal.cpp
		posix/posix_threads.cpp
	)
endif()

if( NOT SKTECH4_STATIC_GAME )
	target_compile_definitions( engine-sources INTERFACE __DOOM_DLL__ )
endif()

target_link_libraries( engine-sources INTERFACE ${CMAKE_DL_LIBS} )

# dedicated server, which needs a network
if( NOT EMSCRIPTEN )
	add_executable( sktech4ded null/null_gl.cpp null/null_platform.cpp )
	target_compile_definitions( sktech4ded PRIVATE ID_DEDICATED )
	target_link_libraries( sktech4ded PRIVATE engine-sources )
endif()

# the client
if( SKTECH4_CLIENT )
	add_executable( sktech4
		sdl/sdl_audio.cpp
		sdl/sdl_input.cpp
		sdl/sdl_window.cpp
	)
	target_link_libraries( sktech4 PRIVATE engine-sources SDL3::SDL3 )

	if( EMSCRIPTEN )
		target_sources( sktech4 PRIVATE web/web_input.cpp )

		sktech4_web_page( sktech4 )
	else()
		target_sources( sktech4 PRIVATE sdl/sdl_gl.cpp )
	endif()

	if( SKTECH4_WEBGPU )
		target_sources( sktech4 PRIVATE sdl/sdl_webgpu.cpp )
		target_link_libraries( sktech4 PRIVATE renderer-webgpu )
	endif()
endif()

# the client without a window, input or sound: single player maps, map
# compilers and tests on machines with no display
add_executable( sktech4-headless null/null_gl.cpp null/null_platform.cpp )
target_link_libraries( sktech4-headless PRIVATE engine-sources )

if( EMSCRIPTEN )
	sktech4_web_executable( sktech4-headless NODEFS )
else()
	target_sources( sktech4-headless PRIVATE null/null_gl.cpp )
endif()

# The executables of this directory compile the engine. These modules are
# clean of what cmake/options.cmake turns off, new warnings show up
get_target_property( clean_sources engine-sources INTERFACE_SOURCES )
list( FILTER clean_sources INCLUDE REGEX "/(cm|renderer|tools)/" )
set_source_files_properties( ${clean_sources} PROPERTIES
	COMPILE_OPTIONS "${all_warnings}" )
