// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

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
	return SDLWindow_GetNative( sdlWindow );
}
