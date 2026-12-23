# The option SKTECH4_WEBGPU, on wherever there is a WebGPU to build with.
# Browsers have their own, elsewhere it is wgpu-native: external/wgpu.cmake

set( WGPU_VERSION v29.0.1.1 )

set( WGPU_SHA256_linux_x86_64
	95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a )
set( WGPU_SHA256_linux_aarch64
	015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a )

string( TOLOWER "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}" WGPU_PLATFORM )
string( REPLACE "-" "_" hash WGPU_SHA256_${WGPU_PLATFORM} )
set( WGPU_SHA256 ${${hash}} )

# on the web the page has to ask for a device first, which it doesn't yet
if( WGPU_SHA256 AND NOT EMSCRIPTEN )
	set( default ON )
else()
	set( default OFF )
endif()

option( SKTECH4_WEBGPU "Build the WebGPU backend into the client" ${default} )

if( NOT EMSCRIPTEN AND NOT WGPU_SHA256 )
	if( SKTECH4_WEBGPU )
		message( FATAL_ERROR "SKTECH4_WEBGPU: no wgpu-native for "
			"${WGPU_PLATFORM}, see cmake/webgpu.cmake" )
	endif()
	message( STATUS "No wgpu-native for ${WGPU_PLATFORM}, "
		"building without the WebGPU backend" )
endif()
