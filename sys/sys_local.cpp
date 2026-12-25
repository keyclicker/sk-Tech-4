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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"
#include "sys_local.h"

const char *sysLanguageNames[] = {
	"english",
	"spanish",
	"italian",
	"german",
	"french",
	"russian",
	"polish",
	"korean",
	"japanese",
	"chinese",
	nullptr,
};

idCVar sys_lang( "sys_lang", "english", CVAR_SYSTEM | CVAR_ARCHIVE, "",
	sysLanguageNames, idCmdSystem::ArgCompletion_String<sysLanguageNames> );

idSysLocal sysLocal;
idSys     *sys = &sysLocal;

/*
==============================================================================

    idSysLocal: the platform functions for the game modules, which are
    libraries of their own

==============================================================================
*/

void idSysLocal::DebugPrintf( const char *fmt, ... ) {
	va_list argptr;

	va_start( argptr, fmt );
	Sys_DebugVPrintf( fmt, argptr );
	va_end( argptr );
}

void idSysLocal::DebugVPrintf( const char *fmt, va_list arg ) {
	Sys_DebugVPrintf( fmt, arg );
}

double idSysLocal::GetClockTicks() {
	return Sys_GetClockTicks();
}

double idSysLocal::ClockTicksPerSecond() {
	return Sys_ClockTicksPerSecond();
}

cpuid_t idSysLocal::GetProcessorId() {
	return Sys_GetProcessorId();
}

const char *idSysLocal::GetProcessorString() {
	return Sys_GetProcessorString();
}

void idSysLocal::GetCallStack( address_t *callStack, const int callStackSize ) {
	Sys_GetCallStack( callStack, callStackSize );
}

const char *idSysLocal::GetCallStackStr(
	const address_t *callStack, const int callStackSize ) {
	return Sys_GetCallStackStr( callStack, callStackSize );
}

const char *idSysLocal::GetCallStackCurStr( int depth ) {
	return Sys_GetCallStackCurStr( depth );
}

uintptr_t idSysLocal::DLL_Load( const char *dllName ) {
	return Sys_DLL_Load( dllName );
}

void *idSysLocal::DLL_GetProcAddress(
	uintptr_t dllHandle, const char *procName ) {
	return Sys_DLL_GetProcAddress( dllHandle, procName );
}

void idSysLocal::DLL_Unload( uintptr_t dllHandle ) {
	Sys_DLL_Unload( dllHandle );
}

void idSysLocal::DLL_GetFileName(
	const char *baseName, char *dllName, int maxLength ) {
	idStr::snPrintf( dllName, maxLength, "%s.so", baseName );
}

sysEvent_t idSysLocal::GenerateMouseButtonEvent( int button, bool down ) {
	return { SE_KEY, K_MOUSE1 + button - 1, down, 0, nullptr };
}

sysEvent_t idSysLocal::GenerateMouseMoveEvent( int deltax, int deltay ) {
	return { SE_MOUSE, deltax, deltay, 0, nullptr };
}

bool idSysLocal::GetMousePosition( float &x, float &y ) {
	return Sys_GetMousePosition( x, y );
}

/*
=================
Sys_TimeStampToStr

date and time of day, with a tab in between
=================
*/
const char *Sys_TimeStampToStr( ID_TIME_T timeStamp ) {
	static char timeString[64];

	const tm *time = localtime( &timeStamp );
	if ( !time ) {
		return "\t";
	}

	const int day = time->tm_mday;
	const int month = time->tm_mon + 1;
	const int year = time->tm_year + 1900;
	const int hour = time->tm_hour;
	const int minute = time->tm_min;

	if ( !idStr::Icmp( sys_lang.GetString(), "english" ) ) {
		// english gets "month/day/year  hour:min" + "am" or "pm"
		idStr::snPrintf( timeString, sizeof( timeString ),
			"%02d/%02d/%d\t%02d:%02d%s", month, day, year,
			hour > 12       ? hour - 12
				: hour == 0 ? 12
							: hour,
			minute, hour >= 12 ? "pm" : "am" );
	} else {
		// europeans get "day/month/year  24hour:min"
		idStr::snPrintf( timeString, sizeof( timeString ),
			"%02d/%02d/%d\t%02d:%02d", day, month, year, hour, minute );
	}
	return timeString;
}
