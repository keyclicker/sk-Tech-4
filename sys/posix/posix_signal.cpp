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
#include "../sys_local.h"

#include <cerrno>
#include <csignal>
#include <ctime>
#include <unistd.h>

#include "posix_public.h"

/*
==============================================================================

    Signals.

    Somebody asks the engine to end: the handler takes a note, and the main
    thread quits when it looks for events, wherever the signal came in.

    The engine crashed: the handler says where, then the signal does what it
    does without a handler. Nothing is shut down, as nothing can be trusted.

==============================================================================
*/

static const int quitSignals[] = { SIGHUP, SIGINT, SIGTERM };
static const int crashSignals[] = { SIGILL, SIGTRAP, SIGABRT, SIGBUS, SIGFPE,
	SIGSEGV };

static volatile sig_atomic_t quitSignal = 0;

static char fatalError[1024];

static struct {
	int         file = -1;
	const char *text = nullptr;
	size_t      length = 0;
	int         exitCode = 0;
} crashAnswer;

/*
================
QuitHandler

Asked again after a while: the main thread hangs. Right after the first one
it is the same request, `timeout` sends two.
================
*/
static void QuitHandler( int signum ) {
	static volatile time_t asked;

	if ( !quitSignal ) {
		quitSignal = signum;
		asked = time( nullptr );
	} else if ( time( nullptr ) - asked > 2 ) {
		_exit( 128 + signum );
	}
}

/*
================
CrashHandler

SA_RESETHAND brought the default action back: a crash in here ends the
process, and so does the signal after the return
================
*/
static void CrashHandler( int signum, siginfo_t *info, void *context ) {
	// the crash may have left a lock behind that the printing needs
	alarm( 5 );

	Sys_Printf(
		"signal caught: %s\nsi_code %d\n", strsignal( signum ), info->si_code );

#ifndef ID_BT_STUB
	Sys_Printf( "callstack:\n%s", Sys_GetCallStackCurStr( 30 ) );
#endif

	if ( fatalError[0] ) {
		Sys_Printf( "Was in fatal error shutdown: %s\n", fatalError );
	}

	Posix_ShutdownConsoleInput();
	fflush( stdout );

	if ( crashAnswer.text ) {
		[[maybe_unused]] const ssize_t written =
			write( crashAnswer.file, crashAnswer.text, crashAnswer.length );
		_exit( crashAnswer.exitCode );
	}
	raise( signum );
}

/*
================
SetHandler

Leaves a handler alone that is there already: it belongs to a sanitizer,
which knows more about a crash
================
*/
static void SetHandler( int signum, const struct sigaction &action ) {
	struct sigaction old;

	if ( sigaction( signum, nullptr, &old ) == -1
		|| ( old.sa_flags & SA_SIGINFO ) || old.sa_handler != SIG_DFL ) {
		return;
	}
	if ( sigaction( signum, &action, nullptr ) == -1 ) {
		Sys_Printf( "Failed to set the handler of %s: %s\n",
			strsignal( signum ), strerror( errno ) );
	}
}

/*
================
Posix_SetCrashAnswer
================
*/
void Posix_SetCrashAnswer( int file, std::string_view text, int exitCode ) {
	crashAnswer = { file, text.data(), text.size(), exitCode };
}

/*
================
Posix_InitCrashSigs
================
*/
void Posix_InitCrashSigs() {
	struct sigaction crash = {};
	crash.sa_sigaction = CrashHandler;
	crash.sa_flags = SA_SIGINFO | SA_RESETHAND;
	sigemptyset( &crash.sa_mask );

	for ( const int signum : crashSignals ) {
		SetHandler( signum, crash );
	}
}

/*
================
Posix_InitSigs
================
*/
void Posix_InitSigs() {
	struct sigaction quit = {};
	quit.sa_handler = QuitHandler;
	quit.sa_flags = SA_RESTART;
	sigemptyset( &quit.sa_mask );

	for ( const int signum : quitSignals ) {
		SetHandler( signum, quit );
	}

	Posix_InitCrashSigs();

	// a write to a closed pipe returns an error
	signal( SIGPIPE, SIG_IGN );

	// The terminal stops a process in the background that uses it. The engine
	// goes on without.
	signal( SIGTTIN, SIG_IGN );
	signal( SIGTTOU, SIG_IGN );
}

/*
================
Posix_CheckQuitSignal
================
*/
void Posix_CheckQuitSignal() {
	static bool quitting = false;

	if ( quitSignal && !quitting ) {
		quitting = true;
		common->Printf( "%s, quitting\n", strsignal( quitSignal ) );
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
	}
}

/*
==================
Sys_SetFatalError
==================
*/
void Sys_SetFatalError( const char *error ) {
	idStr::Copynz( fatalError, error, sizeof( fatalError ) );
}
