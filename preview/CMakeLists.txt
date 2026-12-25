# Pictures of assets: what draws them, and the program that does it for sk4.
# See docs/cli.md

if( NOT SKTECH4_EDITOR )
	return()
endif()

add_library( preview STATIC
	Preview.cpp
	PreviewImages.cpp
)
target_link_libraries( preview PUBLIC host )

add_library( preview-webgpu STATIC
	webgpu/PreviewDrawing.cpp
	webgpu/PreviewSheet.cpp
)
target_link_libraries( preview-webgpu PUBLIC preview host-webgpu )

# a page draws them in the editor
if( EMSCRIPTEN )
	return()
endif()

# it has the engine of sktech4 in it, without its window
add_executable( sktech4-preview
	main.cpp
	../sys/null/null_gl.cpp
	../sys/null/null_platform.cpp
	../sys/posix/posix_tool.cpp
)
target_sources( sktech4-preview PRIVATE
	"$<FILTER:$<TARGET_OBJECTS:sktech4>,EXCLUDE,/(entry|sdl_[a-z]+)[.]cpp>" )
target_link_libraries( sktech4-preview PRIVATE
	arb-wgsl
	miniz
	preview-webgpu
	stb
	${CMAKE_DL_LIBS}
)

if( SKTECH4_STATIC_GAME )
	target_sources( sktech4-preview PRIVATE
		$<TARGET_OBJECTS:${SKTECH4_STATIC_GAME}> )
endif()
