// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>

#include <fcntl.h>
#include <unistd.h>

#include "../../idlib/precompiled.h"

#include "../sys_tool.h"
#include "posix_public.h"

/*
================
Sys_InitTool

Unlike the engine, a tool dies of a signal that asks for it, and of a closed
pipe
================
*/
void Sys_InitTool() {
	Posix_InitCrashSigs();
	Posix_InitPThreads();

	// sets the base time
	Sys_Milliseconds();
}

/*
================
Sys_TakeStdout

A second descriptor for stdout. The first one becomes stderr
================
*/
FILE *Sys_TakeStdout() {
	fflush( stdout );

	const int descriptor = fcntl( STDOUT_FILENO, F_DUPFD_CLOEXEC, 3 );
	dup2( STDERR_FILENO, STDOUT_FILENO );

	// closed by whoever started us
	FILE *file = descriptor == -1 ? nullptr : fdopen( descriptor, "w" );
	return file ? file : stdout;
}

bool Sys_IsTerminal( FILE *file ) {
	return isatty( fileno( file ) );
}

void Sys_SetCrashAnswer( FILE *file, const std::string &text, int exitCode ) {
	Posix_SetCrashAnswer( fileno( file ), text, exitCode );
}

void Sys_ExitTool( int exitCode ) {
	fflush( nullptr );
	_Exit( exitCode );
}

/*
================
Sys_ConfigFolder
================
*/
std::string Sys_ConfigFolder() {
	const char *folder = getenv( "XDG_CONFIG_HOME" );
	if ( folder && folder[0] ) {
		return folder;
	}

	const char *home = getenv( "HOME" );
	return home && home[0] ? std::string( home ) + "/.config" : "";
}
