// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the WebGPU backend and the platform need from each other. No type of
// WebGPU appears here: only renderer/webgpu/ may use them.

#ifndef __WEBGPU_PUBLIC_H__
#define __WEBGPU_PUBLIC_H__

enum class windowSystem_t {
	NONE, // nothing to present to, the frames stay in a texture
	X11,
	WAYLAND,
	CANVAS // of a web page
};

struct nativeWindow_t {
	windowSystem_t system = windowSystem_t::NONE;

	void       *display = nullptr; // Display or wl_display
	void       *surface = nullptr; // wl_surface
	uint64_t    window = 0;        // of X11
	const char *canvas = nullptr;  // CSS selector
};

/*
==============================================================================

    Implemented by the platform.

==============================================================================
*/

// What Sys_OpenWindow opened
nativeWindow_t WebGPUWindow_GetNative();

/*
==============================================================================

    Implemented by the backend.

==============================================================================
*/

// Look for a GPU and call back when there is a device, once in the life of
// the program. A browser only answers after main has returned, so there the
// engine starts from the callback. Elsewhere the backend asks by itself.
void WebGPU_RequestDevice( void ( *ready )() );

#endif /* !__WEBGPU_PUBLIC_H__ */
