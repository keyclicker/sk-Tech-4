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
#include "../../idlib/precompiled.h"
#include "../sys_local.h"

#include <cerrno>
#include <climits>
#include <ctime>
#include <dirent.h>
#include <dlfcn.h>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "posix_public.h"

// pid - useful when you attach to gdb..
idCVar com_pid(
	"com_pid", "0", CVAR_INTEGER | CVAR_INIT | CVAR_SYSTEM, "process id" );

// exit - quit - error --------------------------------------------------------

static int quitCode = EXIT_SUCCESS;

// a process to start once everything has shut down
static std::string exitCommand;

/*
================
Posix_Exit

The engine is shut down, or too broken for it. The destructors of its
globals run in no good order and use memory that is gone, so skip them.
================
*/
[[noreturn]] static void Posix_Exit( int code ) {
	Posix_ShutdownConsoleInput();
	Posix_StopAsyncThread();
	fflush( nullptr );

	if ( !exitCommand.empty() ) {
		Posix_StartProcess( exitCommand.c_str(), false );
	}
	_Exit( code );
}

/*
================
Posix_SetExit
================
*/
void Posix_SetExit( int code ) {
	quitCode = code;
}

/*
==================
idSysLocal::StartProcess

if !quit, start the process asap
otherwise, push it for execution at exit
(i.e. let complete shutdown of the game and freeing of resources happen)
==================
*/
void idSysLocal::StartProcess( const char *command, bool quit ) {
	if ( quit ) {
		common->DPrintf(
			"Sys_StartProcess %s (delaying until final exit)\n", command );
		exitCommand = command;
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
		return;
	}

	common->DPrintf( "Sys_StartProcess %s\n", command );
	Posix_StartProcess( command );
}

/*
================
Sys_Quit
================
*/
void Sys_Quit() {
	Posix_Exit( quitCode );
}

/*
================
Sys_Milliseconds

A clock nobody sets. It begins somewhere in the first second, as games seed
their random numbers with it.
================
*/
int Sys_Milliseconds() {
	auto now = []( clockid_t clock ) -> int64_t {
		timespec t;
		clock_gettime( clock, &t );
		return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
	};

	static const int64_t base =
		now( CLOCK_MONOTONIC ) - now( CLOCK_REALTIME ) % 1000;

	return (int)( now( CLOCK_MONOTONIC ) - base );
}

/*
================
Sys_Mkdir
================
*/
void Sys_Mkdir( const char *path ) {
	mkdir( path, 0777 );
}

/*
================
Sys_ListFiles
================
*/
int Sys_ListFiles(
	const char *directory, const char *extension, idStrList &list ) {
	const bool debug = cvarSystem->GetCVarBool( "fs_debug" );

	list.Clear();

	if ( !extension ) {
		extension = "";
	}

	// passing a slash as extension will find directories
	const bool dironly = !strcmp( extension, "/" );
	const bool anyExtension = dironly || !extension[0];

	// NOTE: case sensitivity of directory path can screw us up here
	DIR *fdir = opendir( directory );
	if ( !fdir ) {
		if ( debug ) {
			common->Printf( "Sys_ListFiles: opendir %s failed\n", directory );
		}
		return -1;
	}

	while ( const dirent *d = readdir( fdir ) ) {
		if ( !anyExtension ) {
			idStr found;
			idStr( d->d_name ).ExtractFileExtension( found );
			if ( found.Icmp( extension + 1 ) != 0 ) {
				continue;
			}
		}

		// follows links, unlike what readdir tells
		struct stat st;
		if ( fstatat( dirfd( fdir ), d->d_name, &st, 0 ) == -1
			|| S_ISDIR( st.st_mode ) != dironly ) {
			continue;
		}
		list.Append( d->d_name );
	}

	closedir( fdir );

	if ( debug ) {
		common->Printf(
			"Sys_ListFiles: %d entries in %s\n", list.Num(), directory );
	}

	return list.Num();
}

/*
================
Posix_Cwd
================
*/
const char *Posix_Cwd() {
	static char cwd[MAX_OSPATH];

	if ( !getcwd( cwd, sizeof( cwd ) ) ) {
		cwd[0] = 0;
	}
	return cwd;
}

/*
=================
Sys_DLL_Load
=================
*/
uintptr_t Sys_DLL_Load( const char *path ) {
	void *handle = dlopen( path, RTLD_NOW );
	if ( !handle ) {
		Sys_Printf( "dlopen '%s' failed: %s\n", path, dlerror() );
	}
	return (uintptr_t)handle;
}

/*
=================
Sys_DLL_GetProcAddress
=================
*/
void *Sys_DLL_GetProcAddress( uintptr_t handle, const char *sym ) {
	void *address = dlsym( (void *)handle, sym );
	if ( !address ) {
		Sys_Printf( "dlsym '%s' failed: %s\n", sym, dlerror() );
	}
	return address;
}

/*
=================
Sys_DLL_Unload
=================
*/
void Sys_DLL_Unload( uintptr_t handle ) {
	dlclose( (void *)handle );
}

/*
================
Sys_FileTimeStamp
================
*/
ID_TIME_T Sys_FileTimeStamp( FILE *fp ) {
	struct stat st;
	fstat( fileno( fp ), &st );
	return st.st_mtime;
}

/*
===========
Sys_GetDriveFreeSpace

in megabytes, plenty for a directory that isn't there yet
===========
*/
int Sys_GetDriveFreeSpace( const char *path ) {
	struct statvfs st;

	if ( statvfs( path, &st ) == -1 ) {
		return INT_MAX;
	}

	const uint64_t megabytes = (uint64_t)st.f_bavail * st.f_frsize >> 20;
	return (int)Min<uint64_t>( megabytes, INT_MAX );
}

/*
===============
Posix_EarlyInit
===============
*/
void Posix_EarlyInit() {
	Posix_InitSigs();
	// set the base time
	Sys_Milliseconds();
	Posix_InitPThreads();
}

/*
===============
Posix_LateInit
===============
*/
void Posix_LateInit() {
	Posix_InitConsoleInput();
	com_pid.SetInteger( getpid() );
	common->Printf( "pid: %d\n", com_pid.GetInteger() );
	common->Printf( "%d MB System Memory\n", Sys_GetSystemRam() );
#ifndef ID_DEDICATED
	common->Printf( "%d MB Video Memory\n", Sys_GetVideoRam() );
#endif
	Posix_StartAsyncThread();
}

/*
================
Sys_GenerateEvents

called during frame loops, pacifier updates etc.
================
*/
void Sys_GenerateEvents() {
	Posix_CheckQuitSignal();

	if ( const char *line = Posix_ConsoleInput() ) {
		const int size = strlen( line ) + 1;
		void     *copy = Mem_Alloc( size );

		memcpy( copy, line, size );
		Sys_QueEvent( SE_CONSOLE, 0, 0, size, copy );
	}

	Sys_PumpInput();
}

/*
===============
low level output
===============
*/

/*
================
UTF8Length

The bytes of the UTF-8 character at the start of text, 0 if there is none
================
*/
static int UTF8Length( const char *text ) {
	const unsigned char first = text[0];
	const int           length = first < 0xc2 ? 0
				  : first < 0xe0              ? 2
				  : first < 0xf0              ? 3
				  : first < 0xf5              ? 4
											  : 0;

	for ( int i = 1; i < length; i++ ) {
		if ( ( text[i] & 0xc0 ) != 0x80 ) {
			return 0;
		}
	}
	return length;
}

/*
================
Posix_PutText

The engine's text is Latin-1, but a path in it may be UTF-8 already
================
*/
void Posix_PutText( const char *text ) {
	while ( const unsigned char c = *text ) {
		if ( c < 0x80 ) {
			putchar( c );
			text++;
		} else if ( const int length = UTF8Length( text ) ) {
			fwrite( text, 1, length, stdout );
			text += length;
		} else {
			putchar( 0xc0 | c >> 6 );
			putchar( 0x80 | ( c & 0x3f ) );
			text++;
		}
	}
}

/*
================
Sys_DebugVPrintf
================
*/
void Sys_DebugVPrintf( const char *fmt, va_list arg ) {
	// no memory from the heap, which may be what is broken
	char text[MAX_STRING_CHARS * 8];
	idStr::vsnPrintf( text, sizeof( text ), fmt, arg );

	tty_Hide();
	Posix_PutText( text );
	tty_Show();
}

void Sys_DebugPrintf( const char *fmt, ... ) {
	va_list argptr;

	va_start( argptr, fmt );
	Sys_DebugVPrintf( fmt, argptr );
	va_end( argptr );
}

void Sys_Printf( const char *msg, ... ) {
	va_list argptr;

	va_start( argptr, msg );
	Sys_DebugVPrintf( msg, argptr );
	va_end( argptr );
}

/*
================
Sys_Error
================
*/
void Sys_Error( const char *error, ... ) {
	va_list argptr;

	Sys_Printf( "Sys_Error: " );
	va_start( argptr, error );
	Sys_DebugVPrintf( error, argptr );
	va_end( argptr );
	Sys_Printf( "\n" );

	Posix_Exit( EXIT_FAILURE );
}
