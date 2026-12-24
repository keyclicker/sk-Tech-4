// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SDL3/SDL.h>

#include "../native_window.h"

// What a graphics API needs to know of a window of SDL
nativeWindow_t SDLWindow_GetNative( SDL_Window *window );
