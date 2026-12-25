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

#pragma once

/*
==============================================================

    Implements idSys with the Sys_ functions of the platform

==============================================================
*/

class idSysLocal : public idSys {
public:
	void DebugPrintf( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	void DebugVPrintf( const char *fmt, va_list arg ) override;

	double GetClockTicks() override;
	double ClockTicksPerSecond() override;
	cpuid_t GetProcessorId() override;
	const char *GetProcessorString() override;

	// what is left of the x87 and of Windows, the game and idlib still ask
	const char *FPU_GetState() override { return ""; }
	bool FPU_StackIsEmpty() override { return true; }
	void FPU_SetFTZ( bool enable ) override {}
	void FPU_SetDAZ( bool enable ) override {}
	void FPU_EnableExceptions( int exceptions ) override {}

	bool LockMemory( void *ptr, int bytes ) override { return true; }
	bool UnlockMemory( void *ptr, int bytes ) override { return true; }

	void GetCallStack( address_t *callStack, const int callStackSize ) override;
	const char *GetCallStackStr(
		const address_t *callStack, const int callStackSize ) override;
	const char *GetCallStackCurStr( int depth ) override;
	void ShutdownSymbols() override {}

	uintptr_t DLL_Load( const char *dllName ) override;
	void *DLL_GetProcAddress(
		uintptr_t dllHandle, const char *procName ) override;
	void DLL_Unload( uintptr_t dllHandle ) override;
	void DLL_GetFileName(
		const char *baseName, char *dllName, int maxLength ) override;

	sysEvent_t GenerateMouseButtonEvent( int button, bool down ) override;
	sysEvent_t GenerateMouseMoveEvent( int deltax, int deltay ) override;
	bool GetMousePosition( float &x, float &y ) override;

	void OpenURL( const char *url, bool quit ) override;
	void StartProcess( const char *exeName, bool quit ) override;
};

/*
==============================================================

    Input events, sys_events.cpp

==============================================================
*/

// implemented by the platform layer: adds what happened since the last call
void Sys_PumpInput();

// for the console, menus and binds
void Sys_QueEvent(
	sysEventType_t type, int value, int value2, int ptrLength, void *ptr );

// for the player's usercmd
void Sys_AddKeyboardPoll( int key, bool state );
void Sys_AddMousePoll( int action, int value );
