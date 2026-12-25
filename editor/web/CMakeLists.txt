# The editor on the canvas of a page. web/edit.mjs serves it

target_sources( sktech4-editor PRIVATE
	EditorPage.cpp
	EditorPageJobs.cpp

	../../sys/posix/posix_tool.cpp
	../../sys/web/web_toolkit.cpp
)

sktech4_web_module( sktech4-editor )
sktech4_web_engine( sktech4-editor )
set( library ${PROJECT_SOURCE_DIR}/sys/web/web_toolkit.js )
set_property( TARGET sktech4-editor APPEND PROPERTY LINK_DEPENDS ${library} )
target_link_options( sktech4-editor PRIVATE
	--js-library=${library}
	-sENVIRONMENT=web
	-sEXPORT_NAME=createEditor
	-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,UTF8ToString,callMain
	-sFORCE_FILESYSTEM
)
sktech4_web_folder( sktech4-editor
	${PROJECT_SOURCE_DIR}/web/editor
	${CMAKE_BINARY_DIR}/editor-www )
