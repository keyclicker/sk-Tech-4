// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the WebGPU backend and the platform need from each other. No type of
// WebGPU appears here: only renderer/webgpu/ may use them.

#pragma once

#include "../../sys/native_window.h"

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
