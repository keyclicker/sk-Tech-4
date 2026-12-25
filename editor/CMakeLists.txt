# sktech4-editor, the level editor. See docs/editor.md.
#
# The library is what can be tested without a GPU. The program has the engine
# of sktech4 in it, without its window: that is the toolkit's.

add_library( editor STATIC
	EditorCamera.cpp
	EditorGeometry.cpp
	EditorLines.cpp
	EditorPicking.cpp
	EditorSelection.cpp
)
target_link_libraries( editor PUBLIC edit toolkit )

if( NOT SKTECH4_EDITOR )
	return()
endif()

add_subdirectory( webgpu )

add_executable( sktech4-editor
	Editor.cpp
	EditorEngine.cpp
	EditorInspector.cpp
	EditorLevel.cpp
	EditorOutliner.cpp
	EditorScene.cpp
	EditorScript.cpp
	EditorViewport.cpp
	main.cpp
	webgpu/EditorView.cpp

	../cli/Settings.cpp
	../cli/ToolEngine.cpp
	../sys/null/null_gl.cpp
	../sys/null/null_platform.cpp
	../sys/posix/posix_tool.cpp
	../sys/sdl/sdl_native.cpp
	../sys/sdl/sdl_toolkit.cpp
)

# sktech4 has the same engine, the objects are linked again
target_sources( sktech4-editor PRIVATE
	"$<FILTER:$<TARGET_OBJECTS:sktech4>,EXCLUDE,/(entry|sdl_[a-z]+)[.]cpp>" )

target_link_libraries( sktech4-editor PRIVATE
	arb-wgsl
	editor
	editor-webgpu
	miniz
	SDL3::SDL3
	stb
	${CMAKE_DL_LIBS}
)

if( SKTECH4_STATIC_GAME )
	target_sources( sktech4-editor PRIVATE
		$<TARGET_OBJECTS:${SKTECH4_STATIC_GAME}> )
endif()
