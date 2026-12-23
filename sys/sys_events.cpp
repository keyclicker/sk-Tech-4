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

#include "../idlib/precompiled.h"
#pragma hdrstop

#include "sys_local.h"

/*
==============================================================================

    Events from the platform to the engine.

    The platform layer adds them in Sys_PumpInput. There are two streams:
    the queue feeds the console, menus and binds, the polled lists feed the
    player's usercmd.

==============================================================================
*/

static const int MAX_QUED_EVENTS = 256;
static const int MASK_QUED_EVENTS = MAX_QUED_EVENTS - 1;

static sysEvent_t eventQue[MAX_QUED_EVENTS];
static int        eventHead, eventTail;

struct keyboardPoll_t {
	int  key;
	bool state;
};

struct mousePoll_t {
	int action;
	int value;
};

// Only a map load leaves them unread for long. What doesn't fit is dropped,
// and the rest is cleared before the player gets control.
static idStaticList<keyboardPoll_t, 256> keyboardPolls;
static idStaticList<mousePoll_t, 256>    mousePolls;

/*
================
Sys_QueEvent

ptr should either be null, or point to a block of data that can be freed later
================
*/
void Sys_QueEvent(
	sysEventType_t type, int value, int value2, int ptrLength, void *ptr ) {
	sysEvent_t *ev = &eventQue[eventHead & MASK_QUED_EVENTS];

	if ( eventHead - eventTail >= MAX_QUED_EVENTS ) {
		common->Printf( "Sys_QueEvent: overflow\n" );
		// we are discarding an event, but don't leak memory
		if ( ev->evPtr ) {
			Mem_Free( ev->evPtr );
			ev->evPtr = NULL;
		}
		eventTail++;
	}

	eventHead++;

	ev->evType = type;
	ev->evValue = value;
	ev->evValue2 = value2;
	ev->evPtrLength = ptrLength;
	ev->evPtr = ptr;
}

/*
================
Sys_GetEvent
================
*/
sysEvent_t Sys_GetEvent( void ) {
	if ( eventHead > eventTail ) {
		eventTail++;

		// the caller owns evPtr from here on
		sysEvent_t &queued = eventQue[( eventTail - 1 ) & MASK_QUED_EVENTS];
		sysEvent_t  ev = queued;
		queued.evPtr = NULL;
		return ev;
	}

	return sysEvent_t{};
}

/*
================
Sys_ClearEvents
================
*/
void Sys_ClearEvents( void ) {
	while ( eventTail < eventHead ) {
		sysEvent_t ev = Sys_GetEvent();
		if ( ev.evPtr ) {
			Mem_Free( ev.evPtr );
		}
	}
	eventHead = eventTail = 0;

	Sys_EndKeyboardInputEvents();
	Sys_EndMouseInputEvents();
}

/*
================
Sys_AddKeyboardPoll
================
*/
void Sys_AddKeyboardPoll( int key, bool state ) {
	keyboardPolls.Append( { key, state } );
}

/*
================
Sys_AddMousePoll
================
*/
void Sys_AddMousePoll( int action, int value ) {
	mousePolls.Append( { action, value } );
}

/*
================
Sys_PollKeyboardInputEvents

the mouse is always polled first, that pumps the keyboard as well
================
*/
int Sys_PollKeyboardInputEvents( void ) {
	return keyboardPolls.Num();
}

/*
================
Sys_ReturnKeyboardInputEvent
================
*/
int Sys_ReturnKeyboardInputEvent( const int n, int &key, bool &state ) {
	if ( n >= keyboardPolls.Num() ) {
		return 0;
	}
	key = keyboardPolls[n].key;
	state = keyboardPolls[n].state;
	return 1;
}

/*
================
Sys_EndKeyboardInputEvents
================
*/
void Sys_EndKeyboardInputEvents( void ) {
	keyboardPolls.SetNum( 0 );
}

/*
================
Sys_PollMouseInputEvents
================
*/
int Sys_PollMouseInputEvents( void ) {
	Sys_PumpInput();
	return mousePolls.Num();
}

/*
================
Sys_ReturnMouseInputEvent
================
*/
int Sys_ReturnMouseInputEvent( const int n, int &action, int &value ) {
	if ( n >= mousePolls.Num() ) {
		return 0;
	}
	action = mousePolls[n].action;
	value = mousePolls[n].value;
	return 1;
}

/*
================
Sys_EndMouseInputEvents
================
*/
void Sys_EndMouseInputEvents( void ) {
	mousePolls.SetNum( 0 );
}
