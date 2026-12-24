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

#pragma once

#include <string_view>

/*
==============================================================================

    Linux, and the web, whose C library offers the same calls.

    entry.cpp or web_entry.cpp call EarlyInit first thing, then start the
    engine, then LateInit.

==============================================================================
*/

void Posix_EarlyInit();
void Posix_LateInit();

void Posix_SetExit( int code ); // what the process returns when it quits

const char *Posix_Cwd();
void Posix_PutText( const char *text ); // to stdout, which wants UTF-8

// signals, posix_signal.cpp
void Posix_InitSigs();
void Posix_InitCrashSigs();   // only those of a crash, InitSigs has them too
void Posix_CheckQuitSignal(); // quits if a signal asked for it

// A crash writes this to a file and ends the process with the code, instead
// of dying of its signal. The text has to stay
void Posix_SetCrashAnswer( int file, std::string_view text, int exitCode );

// threads, posix_threads.cpp or the browser's main loop, web_main.cpp
void Posix_InitPThreads();
void Posix_StartAsyncThread();
void Posix_StopAsyncThread();

// the console on the terminal, posix_terminal.cpp
void Posix_InitConsoleInput();
void Posix_ShutdownConsoleInput();
const char *Posix_ConsoleInput(); // NULL until there is a complete line
void tty_Hide();                  // around anything that prints
void tty_Show();

// if not forking, current process gets replaced
void Posix_StartProcess( const char *command, bool dofork = true );
