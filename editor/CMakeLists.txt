# sktech4-editor, the level editor. See docs/editor.md.
#
# The library is what can be tested without a GPU. The program has the engine
# of sktech4 in it, without its window: that is the toolkit's.

add_library( editor STATIC
	EditorCamera.cpp
	EditorGeometry.cpp
	EditorHandles.cpp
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
	EditorAssetUse.cpp
	EditorAssets.cpp
	EditorCarry.cpp
	EditorCommands.cpp
	EditorCut.cpp
	EditorFaces.cpp
	EditorInspector.cpp
	EditorJobs.cpp
	EditorKeys.cpp
	EditorLevel.cpp
	EditorOutliner.cpp
	EditorPatch.cpp
	EditorPictures.cpp
	EditorPoints.cpp
	EditorProblems.cpp
	EditorScene.cpp
	EditorSurfaces.cpp
	EditorTexture.cpp
	EditorTool.cpp
	EditorUpkeep.cpp
	EditorViewport.cpp
	EditorWindow.cpp
	webgpu/EditorView.cpp

	../sys/null/null_platform.cpp
)

# sktech4 has the same engine, the objects are linked again
target_sources( sktech4-editor PRIVATE
	"$<FILTER:$<TARGET_OBJECTS:sktech4>,EXCLUDE,/(entry|sdl_[a-z]+|web_(entry|input))[.]cpp>" )

target_link_libraries( sktech4-editor PRIVATE
	arb-wgsl
	editor
	editor-webgpu
	host-webgpu
	miniz
	preview-webgpu
	stb
)

if( SKTECH4_STATIC_GAME )
	target_sources( sktech4-editor PRIVATE
		$<TARGET_OBJECTS:${SKTECH4_STATIC_GAME}> )
endif()

if( EMSCRIPTEN )
	add_subdirectory( web )
	return()
endif()

target_sources( sktech4-editor PRIVATE
	EditorProcessJobs.cpp
	EditorScript.cpp
	main.cpp

	../cli/Settings.cpp
	../sys/null/null_gl.cpp
	../sys/posix/posix_tool.cpp
	../sys/sdl/sdl_native.cpp
	../sys/sdl/sdl_toolkit.cpp
)
target_link_libraries( sktech4-editor PRIVATE SDL3::SDL3 ${CMAKE_DL_LIBS} )
