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
#include <deque>
#include <poll.h>
#include <string>
#include <termios.h>
#include <unistd.h>

#include "posix_public.h"

/*
==============================================================================

    The console on the terminal the engine was started from, with tab
    completion and a history.

    The terminal speaks UTF-8, the engine Latin-1. Standard input may be a
    pipe instead: then lines are read as they come, without any editing.

==============================================================================
*/

idCVar in_tty( "in_tty", "1", CVAR_BOOL | CVAR_INIT | CVAR_SYSTEM,
	"terminal tab-completion and history" );

static const int COMMAND_HISTORY = 64;

static bool    ttyEnabled = false;
static termios ttyAttributes; // as they were before us

static idEditField inputField;
static int         inputHidden = 0; // how many tty_Hide want it gone

// The newest line is at the back. historyIndex counts back from there, 0 is
// the line that is edited, which draft keeps meanwhile.
static std::deque<std::string> history;
static int                     historyIndex = 0;
static idEditField             draft;

/*
===============
Posix_InitConsoleInput
===============
*/
void Posix_InitConsoleInput() {
	if ( !in_tty.GetBool() ) {
		Sys_Printf( "terminal support disabled\n" );
		return;
	}

	if ( !isatty( STDIN_FILENO )
		|| tcgetattr( STDIN_FILENO, &ttyAttributes ) == -1 ) {
		Sys_Printf( "terminal support disabled: stdin is not a tty\n" );
		in_tty.SetBool( false );
		return;
	}

	// bytes one by one, all eight bits of them, and we do the echo
	termios raw = ttyAttributes;
	raw.c_lflag &= ~( ECHO | ICANON );
	raw.c_iflag &= ~( ISTRIP | INPCK );
	raw.c_cc[VMIN] = 1;
	raw.c_cc[VTIME] = 0;

	if ( tcsetattr( STDIN_FILENO, TCSADRAIN, &raw ) == -1 ) {
		Sys_Printf( "terminal support disabled: %s\n", strerror( errno ) );
		in_tty.SetBool( false );
		return;
	}

	ttyEnabled = true;
	Sys_Printf( "terminal support enabled ( use +set in_tty 0 to disable )\n" );
}

/*
===============
Posix_ShutdownConsoleInput
===============
*/
void Posix_ShutdownConsoleInput() {
	if ( !ttyEnabled ) {
		return;
	}

	tty_Hide();
	ttyEnabled = false;
	fflush( stdout );
	tcsetattr( STDIN_FILENO, TCSADRAIN, &ttyAttributes );
}

/*
==============================================================================

    Output

==============================================================================
*/

/*
================
tty_Hide

Erases what is edited, so that something else can be printed. The line may
begin with text that was printed without a line end.
================
*/
void tty_Hide() {
	if ( !ttyEnabled || inputHidden++ > 0 ) {
		return;
	}

	if ( const int cursor = inputField.GetCursor() ) {
		printf( "\033[%dD", cursor );
	}
	if ( inputField.GetBuffer()[0] ) {
		// to the end of the line
		fputs( "\033[K", stdout );
	}
}

/*
================
tty_Show
================
*/
void tty_Show() {
	if ( !ttyEnabled ) {
		return;
	}

	assert( inputHidden > 0 );
	if ( --inputHidden > 0 ) {
		return;
	}

	const char *text = inputField.GetBuffer();
	Posix_PutText( text );

	const int back = strlen( text ) - inputField.GetCursor();
	if ( back > 0 ) {
		printf( "\033[%dD", back );
	}
	fflush( stdout );
}

/*
==============================================================================

    Input

==============================================================================
*/

/*
================
ReadByte

-1 if there is nothing to read. Waits a moment inside of a sequence, which
may come in pieces over a slow line.
================
*/
static int ReadByte( int waitMsec = 0 ) {
	pollfd        input = { STDIN_FILENO, POLLIN, 0 };
	unsigned char byte;

	if ( poll( &input, 1, waitMsec ) != 1
		|| read( STDIN_FILENO, &byte, 1 ) != 1 ) {
		return -1;
	}
	return byte;
}

/*
================
RecallHistory

one line back in time with 1, forward with -1, around at the ends
================
*/
static void RecallHistory( int step ) {
	if ( historyIndex == 0 ) {
		draft = inputField;
	}

	const int numLines = history.size() + 1;
	historyIndex = ( historyIndex + step + numLines ) % numLines;

	if ( historyIndex == 0 ) {
		inputField = draft;
	} else {
		inputField.SetBuffer( history[history.size() - historyIndex].c_str() );
	}
}

/*
================
EscapeSequence

What a terminal sends for keys without a character: ESC [ number ~, or
ESC [ letter, or ESC O letter
================
*/
static void EscapeSequence() {
	const int WAIT = 20;

	const int kind = ReadByte( WAIT );
	if ( kind != '[' && kind != 'O' ) {
		return;
	}

	// numbers, with modifiers after a semicolon
	int number = 0;
	int c = ReadByte( WAIT );
	while ( c >= '0' && c <= '?' ) {
		if ( c <= '9' ) {
			number = ( number * 10 + c - '0' ) % 1000;
		}
		c = ReadByte( WAIT );
	}

	const int end = strlen( inputField.GetBuffer() );

	switch ( c ) {
		case 'A': RecallHistory( 1 ); break;
		case 'B': RecallHistory( -1 ); break;
		case 'C': inputField.KeyDownEvent( K_RIGHTARROW ); break;
		case 'D': inputField.KeyDownEvent( K_LEFTARROW ); break;
		case 'H': inputField.SetCursor( 0 ); break;
		case 'F': inputField.SetCursor( end ); break;

		case '~':
			switch ( number ) {
				case 1:
				case 7: inputField.SetCursor( 0 ); break;
				case 2: inputField.KeyDownEvent( K_INS ); break;
				case 3: inputField.KeyDownEvent( K_DEL ); break;
				case 4:
				case 8: inputField.SetCursor( end ); break;
			}
			break;
	}
}

/*
================
TextByte

Characters that Latin-1 lacks are dropped
================
*/
static void TextByte( int byte ) {
	if ( byte < 0x80 ) {
		inputField.CharEvent( byte );
		return;
	}

	// the first byte of a sequence says how many follow, six bits in each
	int follow = byte >= 0xf0 ? 3 : byte >= 0xe0 ? 2 : byte >= 0xc0 ? 1 : 0;
	int ch = byte & ( 0x3f >> follow );

	for ( ; follow > 0; follow-- ) {
		const int next = ReadByte( 20 );
		if ( next == -1 || ( next & 0xc0 ) != 0x80 ) {
			return;
		}
		ch = ch << 6 | ( next & 0x3f );
	}

	if ( byte >= 0xc0 && ch >= 0xa0 && ch <= 0xff ) {
		inputField.CharEvent( ch );
	}
}

/*
================
EditLine

Handles the keys pressed since the last call, true if the last one was enter
================
*/
static bool EditLine() {
	int key = ReadByte();
	if ( key == -1 ) {
		return false;
	}

	tty_Hide();

	bool entered = false;
	for ( ; key != -1; key = ReadByte() ) {
		if ( key == '\n' ) {
			entered = true;
			break;
		}

		switch ( key ) {
			case 1: inputField.SetCursor( 0 ); break; // ctrl-a
			case 5:                                   // ctrl-e
				inputField.SetCursor( strlen( inputField.GetBuffer() ) );
				break;
			case 127:
			case '\b': inputField.CharEvent( K_BACKSPACE ); break;
			case '\t': inputField.AutoComplete(); break;
			case 27: EscapeSequence(); break;
			default:
				if ( key >= ' ' ) {
					TextByte( key );
				}
				break;
		}
	}

	tty_Show();
	return entered;
}

/*
================
ReadPipe

one line, without a wait for the rest of it
================
*/
static bool ReadPipe( std::string &line ) {
	static std::string pending;
	static bool        closed = false;

	while ( !closed ) {
		if ( const size_t end = pending.find( '\n' );
			end != std::string::npos ) {
			line = pending.substr( 0, end );
			pending.erase( 0, end + 1 );
			return true;
		}

		pollfd input = { STDIN_FILENO, POLLIN, 0 };
		if ( poll( &input, 1, 0 ) != 1 ) {
			return false;
		}

		char          text[1024];
		const ssize_t length = read( STDIN_FILENO, text, sizeof( text ) );
		if ( length <= 0 ) {
			closed = true;
			line = pending;
			return !pending.empty();
		}
		pending.append( text, length );
	}
	return false;
}

/*
================
Posix_ConsoleInput

A complete line that was typed or piped in, NULL if there is none yet. Valid
until the next call.
================
*/
const char *Posix_ConsoleInput() {
	static std::string line;

	if ( !ttyEnabled ) {
		return ReadPipe( line ) ? line.c_str() : nullptr;
	}

	if ( !EditLine() ) {
		return nullptr;
	}
	putchar( '\n' );

	line = inputField.GetBuffer();
	inputField.Clear();

	if ( !line.empty() ) {
		history.push_back( line );
	}
	if ( history.size() > COMMAND_HISTORY ) {
		history.pop_front();
	}
	historyIndex = 0;

	return line.c_str();
}
