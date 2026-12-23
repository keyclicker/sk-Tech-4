# wgpu-native, static: the target wgpu-native. Browsers have WebGPU, and
# Emscripten the same webgpu.h, as a port.

include( FetchContent )

add_library( wgpu-native INTERFACE )

if( EMSCRIPTEN )
	target_compile_options( wgpu-native INTERFACE --use-port=emdawnwebgpu )
	target_link_options( wgpu-native INTERFACE --use-port=emdawnwebgpu )
	return()
endif()

FetchContent_Declare( wgpu
	URL https://github.com/gfx-rs/wgpu-native/releases/download/${WGPU_VERSION}/wgpu-${WGPU_PLATFORM}-release.zip
	URL_HASH SHA256=${WGPU_SHA256}
)
FetchContent_MakeAvailable( wgpu )

target_include_directories( wgpu-native SYSTEM INTERFACE
	${wgpu_SOURCE_DIR}/include
)
target_link_libraries( wgpu-native INTERFACE
	${wgpu_SOURCE_DIR}/lib/libwgpu_native.a
	${CMAKE_DL_LIBS} m pthread
)
