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

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "../../sound/snd_local.h"
#include "../sys_local.h"

/*
===============================================================================

	Null platform.

	No window, input or sound device. The OpenGL backend draws with a driver
	that does nothing, see null_gl.cpp, and the sound system mixes into a
	buffer nobody hears, so both run as they do in the real client.

===============================================================================
*/

/*
===============================================================================

	Input

===============================================================================
*/

void Sys_InitInput( void ) { }

void Sys_ShutdownInput( void ) { }

void Sys_GrabMouseCursor( bool grabIt ) { }

void Sys_PumpInput( void ) { }

char *Sys_GetClipboardData( void ) {
	return NULL;
}

void Sys_SetClipboardData( const char *string ) { }

unsigned char Sys_MapCharForKey( int key ) {
	return (unsigned char)key;
}

/*
===============================================================================

	Window

===============================================================================
*/

bool Sys_OpenWindow( const glimpParms_t &parms ) {
	// a null desktop, for r_mode -2
	const bool desktop = !parms.width || !parms.height;

	glConfig.vidWidth = desktop ? SCREEN_WIDTH : parms.width;
	glConfig.vidHeight = desktop ? SCREEN_HEIGHT : parms.height;
	glConfig.isFullscreen = parms.fullScreen;
	return true;
}

void Sys_SetWindowParms( const glimpParms_t &parms ) { }

void Sys_CloseWindow( void ) { }

/*
================
Sys_GetVideoRam

returns in megabytes
================
*/
int Sys_GetVideoRam( void ) {
	return 512;
}

/*
===============================================================================

	Sound

===============================================================================
*/

class idAudioHardwareNull : public idAudioHardware {
public:
	virtual bool			Initialize( void ) { return true; }

	virtual void			Write( void ) { }

	virtual int				GetNumberOfSpeakers( void ) { return NUM_SPEAKERS; }
	virtual short *			GetMixBuffer( void ) { return mixBuffer; }

private:
	static const int		NUM_SPEAKERS = 2;

	short					mixBuffer[MIXBUFFER_SAMPLES * NUM_SPEAKERS];
};

/*
================
idAudioHardware::Alloc
================
*/
idAudioHardware *idAudioHardware::Alloc( void ) {
	return new idAudioHardwareNull;
}
