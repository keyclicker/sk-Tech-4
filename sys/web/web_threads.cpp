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

#include "../posix/posix_public.h"

/*
==============================================================================

    The one thread there is.

    The async tic runs from the main loop, so there is nobody to lock out.
    Waiting would freeze the page, and forever if it is for an event: code
    that does so must ask SYS_CAN_WAIT first.

==============================================================================
*/

xthreadInfo asyncThread;

xthreadInfo *g_threads[MAX_THREADS];
int          g_thread_count = 0;

void Posix_InitPThreads( void ) {}

void Sys_EnterCriticalSection( int index ) {}

void Sys_LeaveCriticalSection( int index ) {}

void Sys_TriggerEvent( int index ) {}

/*
==================
Sys_WaitForEvent
==================
*/
void Sys_WaitForEvent( int index ) {
	Sys_Error( "waiting for event %d would hang the page", index );
}

/*
==================
Sys_Sleep
==================
*/
void Sys_Sleep( int msec ) {
	Sys_Printf( "WARNING: a page can't sleep for %d msec\n", msec );
	assert( !"Sys_Sleep in a page" );
}

/*
==================
Sys_CreateThread
==================
*/
void Sys_CreateThread( xthread_t function, void *parms,
	xthreadPriority priority, xthreadInfo &info, const char *name,
	xthreadInfo **threads, int *thread_count ) {
	common->Error( "Sys_CreateThread: there are no threads for '%s'", name );
}

/*
==================
Sys_GetThreadName
==================
*/
const char *Sys_GetThreadName( int *index ) {
	if ( index ) {
		*index = -1;
	}
	return "main";
}
