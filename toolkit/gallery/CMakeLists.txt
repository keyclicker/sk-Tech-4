# The gallery: every widget, in a window or a page. See main.cpp

add_executable( sktech4-toolkit
	Gallery.cpp
	GalleryLevel.cpp
	GalleryView.cpp
	GalleryWidgets.cpp
	main.cpp
)
target_link_libraries( sktech4-toolkit PRIVATE toolkit-webgpu )

if( EMSCRIPTEN )
	target_sources( sktech4-toolkit PRIVATE
		${PROJECT_SOURCE_DIR}/sys/web/web_toolkit.cpp )

	sktech4_web_module( sktech4-toolkit )
	set( library ${PROJECT_SOURCE_DIR}/sys/web/web_toolkit.js )
	set_property( TARGET sktech4-toolkit APPEND PROPERTY LINK_DEPENDS ${library} )
	target_link_options( sktech4-toolkit PRIVATE
		--js-library=${library}
		-sENVIRONMENT=web
		-sEXPORT_NAME=createGallery
		-sEXPORTED_RUNTIME_METHODS=UTF8ToString
		-sALLOW_MEMORY_GROWTH
		-sINITIAL_MEMORY=64MB
		-sSTACK_SIZE=1MB
	)
	sktech4_web_folder( sktech4-toolkit
		${PROJECT_SOURCE_DIR}/web/toolkit
		${CMAKE_BINARY_DIR}/toolkit-www )
else()
	target_sources( sktech4-toolkit PRIVATE
		${PROJECT_SOURCE_DIR}/sys/sdl/sdl_native.cpp
		${PROJECT_SOURCE_DIR}/sys/sdl/sdl_toolkit.cpp
		GalleryScript.cpp
	)
	target_link_libraries( sktech4-toolkit PRIVATE SDL3::SDL3 )
endif()
