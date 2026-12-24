// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include "../../sys/native_window.h"
#include "KitDevice.h"

/*
==============================================================================

    What a window shows

    For programs that have a window and no engine. Where there is nothing to
    present to, the pictures go into a texture, so that everything else runs
    as always.

==============================================================================
*/

class idKitSurface {
public:
	idKitSurface( const idKitDevice &device, const nativeWindow_t &window );
	~idKitSurface();

	idKitSurface( const idKitSurface & ) = delete;
	idKitSurface &operator=( const idKitSurface & ) = delete;

	// Of what Draw begins a pass for
	WGPUTextureFormat Format() const { return format; }

	// Draw and present. False if the window has changed under us and the
	// picture is lost: try again
	bool Draw( int newWidth, int newHeight, const kitDraw_t &draw );

private:
	const idKitDevice &device;
	WGPUSurface        surface = nullptr;
	WGPUTextureFormat  format = idKitPicture::FORMAT;
	int                width = 0;
	int                height = 0;

	std::optional<idKitPicture> hidden; // without a surface

	WGPUTexture NextTexture();
};
