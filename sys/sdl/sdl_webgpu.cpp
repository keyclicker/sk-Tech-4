// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "../../renderer/webgpu/webgpu_public.h"
#include "sdl_local.h"

/*
==============================================================================

    What WebGPU draws to in the window of sdl_window.cpp.

==============================================================================
*/

/*
================
WebGPUWindow_GetNative
================
*/
nativeWindow_t WebGPUWindow_GetNative() {
	const SDL_PropertiesID properties = SDL_GetWindowProperties( sdlWindow );
	nativeWindow_t         native;

#ifdef __EMSCRIPTEN__
	// SDL's id is a selector
	native.system = windowSystem_t::CANVAS;
	native.canvas = SDL_GetStringProperty(
		properties, SDL_PROP_WINDOW_EMSCRIPTEN_CANVAS_ID_STRING, "#canvas" );
#else
	const char *driver = SDL_GetCurrentVideoDriver();

	if ( !idStr::Icmp( driver, "x11" ) ) {
		native.system = windowSystem_t::X11;
		native.display = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL );
		native.window = SDL_GetNumberProperty(
			properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0 );
	} else if ( !idStr::Icmp( driver, "wayland" ) ) {
		native.system = windowSystem_t::WAYLAND;
		native.display = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL );
		native.surface = SDL_GetPointerProperty(
			properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL );
	}
#endif

	return native;
}
