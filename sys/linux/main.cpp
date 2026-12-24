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
#include "../posix/posix_public.h"
#include "../sys_local.h"

#include <cerrno>
#include <initializer_list>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

static idStr basepath;
static idStr savepath;

/*
==============
Sys_DefaultSavePath
==============
*/
const char *Sys_DefaultSavePath() {
	const char *home = getenv( "HOME" );

	savepath = va( "%s/.doom3", home ? home : "." );
	return savepath.c_str();
}

/*
==============
Sys_EXEPath
==============
*/
const char *Sys_EXEPath() {
	static char   path[MAX_OSPATH];
	const ssize_t length =
		readlink( "/proc/self/exe", path, sizeof( path ) - 1 );

	if ( length == -1 ) {
		Sys_Printf( "couldn't read /proc/self/exe: %s\n", strerror( errno ) );
	}
	// readlink doesn't terminate
	path[Max<ssize_t>( length, 0 )] = '\0';
	return path;
}

/*
================
HasGameData

the demo is as good as the full game
================
*/
static bool HasGameData( const idStr &path ) {
	struct stat st;

	for ( const char *dir : { BASE_GAMEDIR, DEMO_GAMEDIR } ) {
		idStr testbase = path;
		testbase.AppendPath( dir );

		if ( stat( testbase.c_str(), &st ) != -1 && S_ISDIR( st.st_mode ) ) {
			return true;
		}
	}
	return false;
}

/*
================
Sys_DefaultBasePath

Get the default base path
- binary image path
- current directory
- hardcoded
Try to be intelligent: if there is no game data, try the next path
================
*/
const char *Sys_DefaultBasePath() {
	basepath = Sys_EXEPath();
	basepath.StripFilename();
	if ( HasGameData( basepath ) ) {
		return basepath.c_str();
	}
	common->Printf(
		"no game data in exe path %s, skipping\n", basepath.c_str() );

	basepath = Posix_Cwd();
	if ( HasGameData( basepath ) ) {
		return basepath.c_str();
	}
	common->Printf(
		"no game data in cwd path %s, skipping\n", basepath.c_str() );

	common->Printf( "WARNING: using hardcoded default base path\n" );
	return LINUX_DEFAULT_PATH;
}

/*
===============
Sys_GetConsoleKey
===============
*/
unsigned char Sys_GetConsoleKey( bool shifted ) {
	return shifted ? '~' : '`';
}

/*
===============
Sys_GetProcessorId
===============
*/
cpuid_t Sys_GetProcessorId() {
	return CPUID_GENERIC;
}

/*
===============
Sys_GetProcessorString
===============
*/
const char *Sys_GetProcessorString() {
	return "generic";
}

/*
===============
Sys_GetClockTicks

nanoseconds, the same on every CPU
===============
*/
double Sys_GetClockTicks() {
	timespec now;

	clock_gettime( CLOCK_MONOTONIC, &now );
	return now.tv_sec * 1000000000.0 + now.tv_nsec;
}

/*
===============
Sys_ClockTicksPerSecond
===============
*/
double Sys_ClockTicksPerSecond() {
	return 1000000000.0;
}

/*
================
Sys_GetSystemRam

returns in megabytes
================
*/
int Sys_GetSystemRam() {
	const long count = sysconf( _SC_PHYS_PAGES );
	const long pageSize = sysconf( _SC_PAGE_SIZE );

	if ( count == -1 || pageSize == -1 ) {
		common->Printf( "Sys_GetSystemRam: sysconf failed\n" );
		return 512;
	}

	// round to the nearest 16Mb
	const int mb = (int64_t)count * pageSize / ( 1024 * 1024 );
	return ( mb + 8 ) & ~15;
}

/*
==================
Posix_StartProcess

A command with spaces goes through the shell, one without is a file to run.
If not forking it takes the place of the engine, and keeps its terminal.
==================
*/
void Posix_StartProcess( const char *command, bool dofork ) {
	if ( dofork ) {
		const pid_t child = fork();
		if ( child == -1 ) {
			Sys_Printf( "fork failed: %s\n", strerror( errno ) );
		}
		if ( child != 0 ) {
			return;
		}
	}

	// the terminal may stop what comes next, unlike the engine
	for ( const int signum : { SIGPIPE, SIGTTIN, SIGTTOU } ) {
		signal( signum, SIG_DFL );
	}

	if ( strchr( command, ' ' ) ) {
		execl( "/bin/sh", "sh", "-c", command, nullptr );
	} else {
		// a downloaded file has no exec right yet
		struct stat st;
		if ( stat( command, &st ) == 0 ) {
			chmod( command, st.st_mode | S_IXUSR );
		}
		execl( command, command, nullptr );
	}

	printf( "can't start %s: %s\n", command, strerror( errno ) );
	fflush( stdout );
	_exit( EXIT_FAILURE );
}

/*
=================
IsSafeURL

A game server may ask for an URL, and a shell gets to read it
=================
*/
static bool IsSafeURL( const char *url ) {
	if ( idStr::Icmpn( url, "http://", 7 )
		&& idStr::Icmpn( url, "https://", 8 ) ) {
		return false;
	}
	for ( const char *c = url; *c; c++ ) {
		if ( *c <= ' ' || *c > '~' || *c == '\'' || *c == '\\' ) {
			return false;
		}
	}
	return true;
}

/*
=================
Sys_OpenURL
=================
*/
void idSysLocal::OpenURL( const char *url, bool quit ) {
	const char *script_path;
	idFile     *script_file;
	char        cmdline[1024];

	static bool quit_spamguard = false;

	if ( quit_spamguard ) {
		common->DPrintf(
			"Sys_OpenURL: already in a doexit sequence, ignoring %s\n", url );
		return;
	}

	if ( !IsSafeURL( url ) ) {
		common->Warning( "Sys_OpenURL: not a web address: %s", url );
		return;
	}

	common->Printf( "Open URL: %s\n", url );
	// opening an URL on *nix can mean a lot of things ..
	// just spawn a script instead of deciding for the user :-)

	// look in the savepath first, then in the basepath
	script_path = fileSystem->BuildOSPath(
		cvarSystem->GetCVarString( "fs_savepath" ), "", "openurl.sh" );
	script_file = fileSystem->OpenExplicitFileRead( script_path );
	if ( !script_file ) {
		script_path = fileSystem->BuildOSPath(
			cvarSystem->GetCVarString( "fs_basepath" ), "", "openurl.sh" );
		script_file = fileSystem->OpenExplicitFileRead( script_path );
	}
	if ( !script_file ) {
		common->Printf( "Can't find URL script 'openurl.sh' in either savepath "
						"or basepath\n" );
		common->Printf( "OpenURL '%s' failed\n", url );
		return;
	}
	fileSystem->CloseFile( script_file );

	// if we are going to quit, only accept a single URL before quitting and
	// spawning the script
	if ( quit ) {
		quit_spamguard = true;
	}

	common->Printf( "URL script: %s\n", script_path );

	// StartProcess is going to execute a system() call with that - hence the &
	idStr::snPrintf( cmdline, 1024, "%s '%s' &", script_path, url );
	sys->StartProcess( cmdline, quit );
}
