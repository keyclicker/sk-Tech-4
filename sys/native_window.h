// SPDX-License-Identifier: GPL-3.0-or-later
//
// A window as a graphics API wants it. No type of the platform or of an API
// appears here, both sides include it.

#pragma once

#include <cstdint>

enum class windowSystem_t {
	NONE, // nothing to present to, the frames stay in a texture
	X11,
	WAYLAND,
	CANVAS // of a web page
};

// The window to present to. Which members are set depends on the system.
struct nativeWindow_t {
	windowSystem_t system = windowSystem_t::NONE;

	void       *display = nullptr; // Display or wl_display
	void       *surface = nullptr; // wl_surface
	uint64_t    window = 0;        // of X11
	const char *canvas = nullptr;  // CSS selector
};
