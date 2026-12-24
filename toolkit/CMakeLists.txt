# Our own user interface toolkit. See docs/toolkit.md.
#
# It knows the C++ library and nothing of the engine, so it has no idlib
# either: programs without the engine can use it.

add_library( toolkit STATIC
	Kit.cpp
	KitAreas.cpp
	KitAtlas.cpp
	KitDrawList.cpp
	KitFields.cpp
	KitFonts.cpp
	KitIcons.cpp
	KitInput.cpp
	KitLayout.cpp
	KitLists.cpp
	KitMenus.cpp
	KitPainter.cpp
	KitRobot.cpp
	KitText.cpp
	KitTextEdit.cpp
	KitTheme.cpp
	KitTree.cpp
	KitUtf8.cpp
	KitWidgets.cpp
	fonts/fonts.c
)
target_link_libraries( toolkit PUBLIC sktech4-options PRIVATE stb )

# #embed
set_target_properties( toolkit PROPERTIES C_STANDARD 23 )
target_include_directories( toolkit INTERFACE ${PROJECT_SOURCE_DIR} )

if( SKTECH4_CLIENT AND SKTECH4_WEBGPU )
	add_subdirectory( webgpu )
	add_subdirectory( gallery )
endif()
