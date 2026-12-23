# SDL3, static: the target SDL3::SDL3

include( FetchContent )

# what the engine has no use for
foreach( unused IN ITEMS
	CAMERA DIALOG GPU HAPTIC HIDAPI JOYSTICK RENDER SENSOR TRAY TEST_LIBRARY
)
	set( SDL_${unused} OFF )
endforeach()

set( SDL_SHARED OFF )
set( SDL_STATIC ON )

FetchContent_Declare( SDL3
	URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
	URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
	SYSTEM
	EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable( SDL3 )
