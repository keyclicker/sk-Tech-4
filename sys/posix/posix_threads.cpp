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
#include <sys/types.h>
#include <sys/stat.h>
#include <atomic>
#include <cerrno>
#include <ctime>
#include <pthread.h>

#include "../../idlib/precompiled.h"
#include "posix_public.h"

/*
======================================================
locks
======================================================
*/

// we use an extra lock for the local stuff
const int              MAX_LOCAL_CRITICAL_SECTIONS = MAX_CRITICAL_SECTIONS + 1;
static pthread_mutex_t global_lock[MAX_LOCAL_CRITICAL_SECTIONS];

/*
==================
Sys_EnterCriticalSection
==================
*/
void Sys_EnterCriticalSection( int index ) {
	assert( index >= 0 && index < MAX_LOCAL_CRITICAL_SECTIONS );
	pthread_mutex_lock( &global_lock[index] );
}

/*
==================
Sys_LeaveCriticalSection
==================
*/
void Sys_LeaveCriticalSection( int index ) {
	assert( index >= 0 && index < MAX_LOCAL_CRITICAL_SECTIONS );
	pthread_mutex_unlock( &global_lock[index] );
}

/*
======================================================
wait and trigger events
we use a single lock to manipulate the conditions, MAX_LOCAL_CRITICAL_SECTIONS-1

the semantics match the win32 version. signals raised while no one is waiting
stay raised until a wait happens (which then does a simple pass-through)

NOTE: we use the same mutex for all the events. I don't think this would become
much of a problem cond_wait unlocks atomically with setting the wait condition,
and locks it back before exiting the function the potential for time wasting
lock waits is very low
======================================================
*/

static pthread_cond_t event_cond[MAX_TRIGGER_EVENTS];
static bool           signaled[MAX_TRIGGER_EVENTS];

/*
==================
Sys_WaitForEvent
==================
*/
void Sys_WaitForEvent( int index ) {
	assert( index >= 0 && index < MAX_TRIGGER_EVENTS );
	Sys_EnterCriticalSection( MAX_LOCAL_CRITICAL_SECTIONS - 1 );

	// it may wake up without a signal
	while ( !signaled[index] ) {
		pthread_cond_wait(
			&event_cond[index], &global_lock[MAX_LOCAL_CRITICAL_SECTIONS - 1] );
	}
	signaled[index] = false;
	Sys_LeaveCriticalSection( MAX_LOCAL_CRITICAL_SECTIONS - 1 );
}

/*
==================
Sys_TriggerEvent
==================
*/
void Sys_TriggerEvent( int index ) {
	assert( index >= 0 && index < MAX_TRIGGER_EVENTS );
	Sys_EnterCriticalSection( MAX_LOCAL_CRITICAL_SECTIONS - 1 );
	signaled[index] = true;
	pthread_cond_signal( &event_cond[index] );
	Sys_LeaveCriticalSection( MAX_LOCAL_CRITICAL_SECTIONS - 1 );
}

/*
================
Sys_Sleep
================
*/
void Sys_Sleep( int msec ) {
	struct timespec left = { msec / 1000, ( msec % 1000 ) * 1000000L };

	// keep sleeping when a signal interrupts
	while ( nanosleep( &left, &left ) == -1 && errno == EINTR ) {}
}

/*
======================================================
threads
======================================================
*/

/*
==================
Sys_CreateThread
==================
*/
void Sys_CreateThread(
	xthread_t function, void *parms, xthreadInfo &info, const char *name ) {
	pthread_t thread;

	if ( const int error =
			 pthread_create( &thread, nullptr, function, parms ) ) {
		common->Error(
			"Sys_CreateThread: no thread %s: %s", name, strerror( error ) );
	}
	pthread_detach( thread );

	info.name = name;
	info.threadHandle = (intptr_t)thread;
}

static xthreadInfo       asyncThread;
static std::atomic<bool> asyncStopped;

/*
=================
AsyncThread

Runs a tic every 16 msec, late ones in a row
=================
*/
static THREAD_RETURN_TYPE AsyncThread( void * ) {
	int ticked = Sys_Milliseconds() >> 4;

	while ( !asyncStopped ) {
		// until 1 msec before the next tic
		const int untilTic = 15 - ( Sys_Milliseconds() & 15 );
		if ( untilTic > 0 ) {
			Sys_Sleep( untilTic );
		}

		const int toTicked = Sys_Milliseconds() >> 4;
		while ( ticked < toTicked && !asyncStopped ) {
			common->Async();
			ticked++;
			Sys_TriggerEvent( TRIGGER_EVENT_ONE );
		}
	}

	return nullptr;
}

/*
=================
Posix_StartAsyncThread
=================
*/
void Posix_StartAsyncThread() {
	if ( !asyncThread.threadHandle ) {
		Sys_CreateThread( AsyncThread, nullptr, asyncThread, "Async" );
	}
	common->Printf( "Async thread started\n" );
}

/*
=================
Posix_StopAsyncThread

Doesn't wait for the last tic: after an error it may need a lock that nobody
gives back
=================
*/
void Posix_StopAsyncThread() {
	asyncStopped = true;
}

/*
==================
Posix_InitPThreads
==================
*/
void Posix_InitPThreads() {
	pthread_mutexattr_t attr;

	pthread_mutexattr_init( &attr );
	pthread_mutexattr_settype( &attr, PTHREAD_MUTEX_ERRORCHECK );
	for ( pthread_mutex_t &lock : global_lock ) {
		pthread_mutex_init( &lock, &attr );
	}
	pthread_mutexattr_destroy( &attr );

	for ( pthread_cond_t &cond : event_cond ) {
		pthread_cond_init( &cond, nullptr );
	}
}
