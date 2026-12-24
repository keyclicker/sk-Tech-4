# What the editor draws with WebGPU. Only this folder uses its calls

set( file ${CMAKE_CURRENT_SOURCE_DIR}/lines.wgsl )
set_property( DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file} )
file( READ ${file} text )
file( CONFIGURE OUTPUT EditorShader.cpp @ONLY CONTENT
"#include \"EditorShader.h\"

const char *const editorLinesWgsl = R\"wgsl(@text@)wgsl\";
" )

add_library( editor-webgpu STATIC
	EditorDrawing.cpp
	${CMAKE_CURRENT_BINARY_DIR}/EditorShader.cpp
)
target_include_directories( editor-webgpu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} )
target_link_libraries( editor-webgpu PUBLIC editor toolkit-webgpu )
