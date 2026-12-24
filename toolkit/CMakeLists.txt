# Our own user interface toolkit. See docs/toolkit.md.
#
# It knows the C++ library and nothing of the engine, so it has no idlib
# either: programs without the engine can use it.

add_library( toolkit STATIC
	Kit.cpp
	KitInput.cpp
	KitLayout.cpp
	KitRobot.cpp
	KitText.cpp
	KitTextEdit.cpp
	KitTheme.cpp
	KitTree.cpp
	KitUtf8.cpp
	KitWidgets.cpp
)
target_link_libraries( toolkit PUBLIC sktech4-options )

target_include_directories( toolkit INTERFACE ${PROJECT_SOURCE_DIR} )
