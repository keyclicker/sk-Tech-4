# The toolkit on WebGPU. Only this folder uses its calls

set( file ${CMAKE_CURRENT_SOURCE_DIR}/kit.wgsl )
set_property( DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file} )
file( READ ${file} text )
file( CONFIGURE OUTPUT KitShader.cpp @ONLY CONTENT
"#include \"KitShader.h\"

const char *const kitWgsl = R\"wgsl(@text@)wgsl\";
" )

add_library( toolkit-webgpu STATIC
	KitDevice.cpp
	KitRenderer.cpp
	KitSurface.cpp
	${CMAKE_CURRENT_BINARY_DIR}/KitShader.cpp
)
target_include_directories( toolkit-webgpu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} )
target_link_libraries( toolkit-webgpu PUBLIC toolkit wgpu-native
	PRIVATE stb )
