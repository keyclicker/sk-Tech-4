/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "../sdl/sdl_local.h"
#include "../sys_local.h"

#include <emscripten.h>

/*
==============================================================================

    The mouse, which the browser may take back at any time.

    The rest of the input comes from sys/sdl.

==============================================================================
*/

/*
================
Web_IsMouseWanted

for the page, which may not have it
================
*/
extern "C" EMSCRIPTEN_KEEPALIVE bool Web_IsMouseWanted( void ) {
	return sdlWindow && SDL_GetWindowRelativeMouseMode( sdlWindow );
}

/*
================
Web_LoseMouse

The page calls it when nobody has the mouse any more.

If the engine didn't let go, the player pressed Escape: the browser takes that
key for itself. So the menu opens here. One that is open already stays.
================
*/
extern "C" EMSCRIPTEN_KEEPALIVE void Web_LoseMouse( void ) {
	if ( Web_IsMouseWanted() && session->IsPlaying() ) {
		Sys_QueEvent( SE_KEY, K_ESCAPE, true, 0, NULL );
		Sys_QueEvent( SE_KEY, K_ESCAPE, false, 0, NULL );
	}
}
