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

#include "../sys_local.h"
#include "../posix/posix_public.h"
#include "web_public.h"

#include <emscripten.h>
#include <emscripten/heap.h>

/*
==============================================================================

    Paths

==============================================================================
*/

const char *Sys_DefaultBasePath() {
	return WEB_BASE_PATH;
}

const char *Sys_DefaultSavePath() {
	return WEB_SAVE_PATH;
}

const char *Sys_EXEPath() {
	return "";
}

/*
==============================================================================

    Machine

==============================================================================
*/

cpuid_t Sys_GetProcessorId() {
	return CPUID_GENERIC;
}

const char *Sys_GetProcessorString() {
	return "WebAssembly";
}

double Sys_GetClockTicks() {
	return emscripten_get_now();
}

double Sys_ClockTicksPerSecond() {
	return 1000.0;
}

/*
================
Sys_GetSystemRam

in megabytes, what the heap may grow to
================
*/
int Sys_GetSystemRam() {
	return (int)( emscripten_get_heap_max() >> 20 );
}

/*
==============================================================================

    Input that is not a device

==============================================================================
*/

unsigned char Sys_GetConsoleKey( bool shifted ) {
	return shifted ? '~' : '`';
}

// a page has no terminal
void Posix_InitConsoleInput() {}

void Posix_ShutdownConsoleInput() {}

const char *Posix_ConsoleInput() {
	return nullptr;
}

void tty_Hide() {}

void tty_Show() {}

/*
==============================================================================

    Leaving the engine

==============================================================================
*/

void Posix_StartProcess( const char *command, bool dofork ) {
	Sys_Printf( "can't start '%s' from a page\n", command );
}

EM_JS( void, Web_OpenURL, ( const char *url ),
	{ globalThis.open ?.( UTF8ToString( url ), '_blank', 'noopener' ); } );

void idSysLocal::OpenURL( const char *url, bool quit ) {
	common->Printf( "Open URL: %s\n", url );
	Web_OpenURL( url );
}

/*
==============================================================================

    Main loop

==============================================================================
*/

/*
================
Web_Frame

The browser calls it once per display refresh. The clock decides how many
tics that is, none for most calls on a 144 Hz display.
================
*/
static void Web_Frame() {
	common->Async();

	if ( session->IsFrameReady() ) {
		common->Frame();
	}
}

/*
================
Posix_StartAsyncThread

The browser's thread takes over: it calls Web_Frame for as long as the
engine runs.
================
*/
void Posix_StartAsyncThread() {
	emscripten_set_main_loop( Web_Frame, 0, false );
}

/*
================
Posix_StopAsyncThread
================
*/
void Posix_StopAsyncThread() {
	emscripten_cancel_main_loop();
}
