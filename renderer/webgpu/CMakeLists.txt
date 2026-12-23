# A library of sources, like engine-sources: the client links it

add_library( renderer-webgpu INTERFACE )
target_compile_definitions( renderer-webgpu INTERFACE SKTECH4_WEBGPU )
target_link_libraries( renderer-webgpu INTERFACE arb-wgsl wgpu-native )

target_sources( renderer-webgpu INTERFACE
	Buffer.cpp
	Device.cpp
	Draw.cpp
	DrawInteraction.cpp
	Frame.cpp
	Image.cpp
	Pipeline.cpp
	RenderBackendWebGPU.cpp
	Shader.cpp
	Tools.cpp

	${CMAKE_CURRENT_BINARY_DIR}/shaders.cpp
)

# Each shaders/name.wgsl becomes the string nameWgsl

set( SHADER_DEFINITIONS "" )

foreach( name IN ITEMS
	blendlight
	common
	copy
	depth
	fill
	flat
	fog
	present
	screen
	showdepth
	showintensity
	stage
	stage2d
	stagecube
	tool
)
	set( file ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${name}.wgsl )
	set_property( DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file} )

	file( READ ${file} text )
	string( APPEND SHADER_DEFINITIONS
		"const char * const ${name}Wgsl = R\"wgsl(${text})wgsl\";\n\n" )
endforeach()

configure_file( shaders.cpp.in shaders.cpp @ONLY )
target_include_directories( renderer-webgpu INTERFACE
	${CMAKE_CURRENT_SOURCE_DIR}
)
