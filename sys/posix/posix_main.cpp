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

#include <sys/types.h>
#include <sys/stat.h>
#include <cerrno>
#include <dirent.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <pwd.h>
#include <pthread.h>
#include <dlfcn.h>
#include <csignal>
#include <fcntl.h>

#include "posix_public.h"

// pid - useful when you attach to gdb..
idCVar com_pid(
	"com_pid", "0", CVAR_INTEGER | CVAR_INIT | CVAR_SYSTEM, "process id" );

// exit - quit - error --------------------------------------------------------

static int  set_exit = 0;
static char exit_spawn[1024];

/*
================
Posix_Exit
================
*/
void Posix_Exit( int ret ) {
	Posix_ShutdownConsoleInput();
	// at this point, too late to catch signals
	Posix_ClearSigs();
	if ( asyncThread.threadHandle ) {
		Sys_DestroyThread( asyncThread );
	}
	// process spawning. it's best when it happens after everything has shut
	// down
	if ( exit_spawn[0] ) {
		Sys_DoStartProcess( exit_spawn, false );
	}

	// The engine is shut down, or too broken for it. The destructors of its
	// globals run in no good order and use memory that is gone, so skip them.
	fflush( nullptr );

	// in case of signal, handler tries a common->Quit
	// we use set_exit to maintain a correct exit code
	_Exit( set_exit ? set_exit : ret );
}

/*
================
Posix_SetExit
================
*/
void Posix_SetExit( int ret ) {
	set_exit = ret;
}

/*
===============
Posix_SetExitSpawn
set the process to be spawned when we quit
===============
*/
void Posix_SetExitSpawn( const char *exeName ) {
	idStr::Copynz( exit_spawn, exeName, 1024 );
}

/*
==================
idSysLocal::StartProcess
if !quit, start the process asap
otherwise, push it for execution at exit
(i.e. let complete shutdown of the game and freeing of resources happen)
NOTE: might even want to add a small delay?
==================
*/
void idSysLocal::StartProcess( const char *exeName, bool quit ) {
	if ( quit ) {
		common->DPrintf(
			"Sys_StartProcess %s (delaying until final exit)\n", exeName );
		Posix_SetExitSpawn( exeName );
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
		return;
	}

	common->DPrintf( "Sys_StartProcess %s\n", exeName );
	Sys_DoStartProcess( exeName );
}

/*
================
Sys_Quit
================
*/
void Sys_Quit() {
	Posix_Exit( EXIT_SUCCESS );
}

/*
================
Sys_Milliseconds
================
*/
/* base time in seconds, that's our origin
   timeval:tv_sec is an int:
   assuming this wraps every 0x7fffffff - ~68 years since the Epoch (1970) -
   we're safe till 2038
   using unsigned long data type to work right with Sys_XTimeToSysTime */
unsigned long sys_timeBase = 0;
/* current time in ms, using sys_timeBase as origin
   NOTE: sys_timeBase*1000 + curtime -> ms since the Epoch
     0x7fffffff ms - ~24 days
         or is it 48 days? the specs say int, but maybe it's casted from
         unsigned int?
*/
int Sys_Milliseconds() {
	int            curtime;
	struct timeval tp;

	gettimeofday( &tp, nullptr );

	if ( !sys_timeBase ) {
		sys_timeBase = tp.tv_sec;
		return tp.tv_usec / 1000;
	}

	curtime = ( tp.tv_sec - sys_timeBase ) * 1000 + tp.tv_usec / 1000;

	return curtime;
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
	struct dirent *d;
	DIR           *fdir;
	bool           dironly = false;
	char           search[MAX_OSPATH];
	struct stat    st;
	bool           debug;

	list.Clear();

	debug = cvarSystem->GetCVarBool( "fs_debug" );

	if ( !extension ) {
		extension = "";
	}

	// passing a slash as extension will find directories
	if ( extension[0] == '/' && extension[1] == 0 ) {
		extension = "";
		dironly = true;
	}

	// search
	// NOTE: case sensitivity of directory path can screw us up here
	if ( ( fdir = opendir( directory ) ) == nullptr ) {
		if ( debug ) {
			common->Printf( "Sys_ListFiles: opendir %s failed\n", directory );
		}
		return -1;
	}

	while ( ( d = readdir( fdir ) ) != nullptr ) {
		idStr::snPrintf(
			search, sizeof( search ), "%s/%s", directory, d->d_name );
		if ( stat( search, &st ) == -1 ) {
			continue;
		}
		if ( !dironly ) {
			idStr look( search );
			idStr ext;
			look.ExtractFileExtension( ext );
			if ( extension[0] != '\0' && ext.Icmp( &extension[1] ) != 0 ) {
				continue;
			}
		}
		if ( ( dironly && !( st.st_mode & S_IFDIR ) )
			|| ( !dironly && ( st.st_mode & S_IFDIR ) ) ) {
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

	if ( getcwd( cwd, sizeof( cwd ) - 1 ) ) {
		cwd[MAX_OSPATH - 1] = 0;
	} else {
		cwd[0] = 0;
	}

	return cwd;
}

/*
=================
Sys_GetMemoryStatus
=================
*/
void Sys_GetMemoryStatus( sysMemoryStats_t &stats ) {
	common->Printf( "FIXME: Sys_GetMemoryStatus stub\n" );
}

void Sys_GetCurrentMemoryStatus( sysMemoryStats_t &stats ) {
	common->Printf( "FIXME: Sys_GetCurrentMemoryStatus\n" );
}

void Sys_GetExeLaunchMemoryStatus( sysMemoryStats_t &stats ) {
	common->Printf( "FIXME: Sys_GetExeLaunchMemoryStatus\n" );
}

/*
=================
Sys_Init
Posix_EarlyInit/Posix_LateInit is better
=================
*/
void Sys_Init() {}

/*
=================
Posix_Shutdown
=================
*/
void Posix_Shutdown() {
	Posix_ClearConsoleHistory();
}

/*
=================
Sys_DLL_Load
TODO: OSX - use the native API instead? NSModule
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
	const char *error;
	void       *ret = dlsym( (void *)handle, sym );
	if ( ( error = dlerror() ) != nullptr ) {
		Sys_Printf( "dlsym '%s' failed: %s\n", sym, error );
	}
	return ret;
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
Sys_ShowConsole
================
*/
void Sys_ShowConsole( int visLevel, bool quitOnClose ) {}

// ---------------------------------------------------------------------------

// only relevant when specified on command line
const char *Sys_DefaultCDPath() {
	return "";
}

ID_TIME_T Sys_FileTimeStamp( FILE *fp ) {
	struct stat st;
	fstat( fileno( fp ), &st );
	return st.st_mtime;
}

// stub pretty much everywhere - heavy calling
void Sys_FlushCacheMemory( void *base, int bytes ) {
	//  Sys_Printf("Sys_FlushCacheMemory stub\n");
}

bool Sys_FPU_StackIsEmpty() {
	return true;
}

void Sys_FPU_ClearStack() {}

const char *Sys_FPU_GetState() {
	return "";
}

void Sys_FPU_SetPrecision( int precision ) {}

/*
================
Sys_LockMemory
================
*/
bool Sys_LockMemory( void *ptr, int bytes ) {
	return true;
}

/*
================
Sys_UnlockMemory
================
*/
bool Sys_UnlockMemory( void *ptr, int bytes ) {
	return true;
}

/*
================
Sys_SetPhysicalWorkMemory
================
*/
void Sys_SetPhysicalWorkMemory( int minBytes, int maxBytes ) {
	common->DPrintf( "TODO: Sys_SetPhysicalWorkMemory\n" );
}

/*
===========
Sys_GetDriveFreeSpace
return in MegaBytes
===========
*/
int Sys_GetDriveFreeSpace( const char *path ) {
	common->DPrintf( "TODO: Sys_GetDriveFreeSpace\n" );
	return 1000 * 1024;
}

/*
================
Sys_AlreadyRunning
return true if there is a copy of D3 running already
================
*/
bool Sys_AlreadyRunning() {
	return false;
}

/*
===============
Posix_EarlyInit
===============
*/
void Posix_EarlyInit() {
	memset( &asyncThread, 0, sizeof( asyncThread ) );
	exit_spawn[0] = '\0';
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
	char *s;
	if ( ( s = Posix_ConsoleInput() ) ) {
		char *b;
		int   len;

		len = strlen( s ) + 1;
		b = (char *)Mem_Alloc( len );
		strcpy( b, s );
		Sys_QueEvent( SE_CONSOLE, 0, 0, len, b );
	}

	Sys_PumpInput();
}

/*
===============
low level output
===============
*/

void Sys_DebugPrintf( const char *fmt, ... ) {
	va_list argptr;

	tty_Hide();
	va_start( argptr, fmt );
	vprintf( fmt, argptr );
	va_end( argptr );
	tty_Show();
}

void Sys_DebugVPrintf( const char *fmt, va_list arg ) {
	tty_Hide();
	vprintf( fmt, arg );
	tty_Show();
}

void Sys_Printf( const char *msg, ... ) {
	va_list argptr;

	tty_Hide();
	va_start( argptr, msg );
	vprintf( msg, argptr );
	va_end( argptr );
	tty_Show();
}

void Sys_VPrintf( const char *msg, va_list arg ) {
	tty_Hide();
	vprintf( msg, arg );
	tty_Show();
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
