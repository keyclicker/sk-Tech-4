// SPDX-License-Identifier: GPL-3.0-or-later

#include "sdl_native.h"

#include <string_view>

/*
================
SDLWindow_GetNative
================
*/
nativeWindow_t SDLWindow_GetNative( SDL_Window *window ) {
	const SDL_PropertiesID properties = SDL_GetWindowProperties( window );
	nativeWindow_t         native;

#ifdef __EMSCRIPTEN__
	// SDL's id is a selector
	native.system = windowSystem_t::CANVAS;
	native.canvas = SDL_GetStringProperty(
		properties, SDL_PROP_WINDOW_EMSCRIPTEN_CANVAS_ID_STRING, "#canvas" );
#else
	const std::string_view driver = SDL_GetCurrentVideoDriver();

	if ( driver == "x11" ) {
		native.system = windowSystem_t::X11;
		native.display = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr );
		native.window = SDL_GetNumberProperty(
			properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0 );
	} else if ( driver == "wayland" ) {
		native.system = windowSystem_t::WAYLAND;
		native.display = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr );
		native.surface = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr );
	}
#endif

	return native;
}
