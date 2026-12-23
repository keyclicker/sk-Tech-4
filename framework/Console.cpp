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

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>

void SCR_DrawTextLeftAlign( float &y, const char *text, ... )
	id_attribute( ( format( printf, 2, 3 ) ) );
void SCR_DrawTextRightAlign( float &y, const char *text, ... )
	id_attribute( ( format( printf, 2, 3 ) ) );

constexpr int LINE_WIDTH = 78;
constexpr int TOTAL_LINES = 0x30000 / LINE_WIDTH;
constexpr int CON_TEXTSIZE = TOTAL_LINES * LINE_WIDTH;
constexpr int NUM_CON_TIMES = 4;

// time in msec to hold a key before the console scrolls on by itself
constexpr int CONSOLE_FIRSTREPEAT = 200;

constexpr int COMMAND_HISTORY = 64;

// the console will query the cvar and command systems for
// command completion information

/*
==============================================================================

    idConsoleLocal

    Keeps the last printed lines in a ring of TOTAL_LINES. A cell holds the
    index of its color in the high byte and a Latin-1 character in the low one.

==============================================================================
*/

using conCell_t = uint16_t;

class idConsoleLocal : public idConsole {
public:
	void Init() override;
	void Shutdown() override;
	void LoadGraphics() override;
	bool ProcessEvent( const sysEvent_t *event, bool forceAccept ) override;
	bool Active() override;
	void ClearNotifyLines() override;
	void Close() override;
	void Print( const char *text ) override;
	void Draw( bool forceFullScreen ) override;

	void Dump( const char *toFile );
	void Clear();

	//============================

	const idMaterial *charSetShader = nullptr;

private:
	void KeyDownEvent( int key );

	static conCell_t Cell( int color, int c ) { return color << 8 | c; }
	static int CellChar( conCell_t cell ) { return cell & 0xff; }
	static int CellColor( conCell_t cell ) { return cell >> 8; }

	conCell_t *Line( int number ) {
		return text + ( number % TOTAL_LINES ) * LINE_WIDTH;
	}
	void Linefeed();
	void PrintChar( int color, int c );
	bool WordNeedsNewLine( const char *word );

	void PageUp();
	void PageDown();
	void Top();
	void Bottom();

	void DrawInput();
	void DrawLine( int number, int y, int &currentColor );
	void DrawNotify();
	void DrawSolidConsole( float frac );

	void Scroll();
	void SetDisplayFraction( float frac );
	void UpdateDisplayFraction();

	//============================

	bool keyCatching = false;

	conCell_t text[CON_TEXTSIZE] = {};
	int       current = 0;       // line where next message will be printed
	int       x = 0;             // offset in current line for next print
	int       display = 0;       // bottom of console displays this line
	int       lastKeyEvent = -1; // time of last key event for scroll delay

	float displayFrac = 0; // approaches finalFrac at con_speed
	float finalFrac = 0;   // 0.0 to 1.0 lines of console to display
	int   fracTime = 0;    // time of last displayFrac update

	int vislines = 0; // in scanlines

	// time the line was generated, for transparent notify lines
	int times[NUM_CON_TIMES] = {};

	idEditField historyEditLines[COMMAND_HISTORY];

	// the last line in the history buffer, not masked
	int nextHistoryLine = 0;

	// the line being displayed from history buffer
	// will be <= nextHistoryLine
	int historyLine = 0;

	idEditField consoleField;

	static idCVar con_speed;
	static idCVar con_notifyTime;
	static idCVar con_noPrint;

	const idMaterial *whiteShader = nullptr;
	const idMaterial *consoleShader = nullptr;
};

static idConsoleLocal localConsole;
idConsole            *console = &localConsole;

idCVar idConsoleLocal::con_speed( "con_speed", "3", CVAR_SYSTEM,
	"speed at which the console moves up and down" );
idCVar idConsoleLocal::con_notifyTime( "con_notifyTime", "3", CVAR_SYSTEM,
	"time messages are displayed onscreen when console is pulled up" );
idCVar idConsoleLocal::con_noPrint( "con_noPrint", "1",
	CVAR_BOOL | CVAR_SYSTEM | CVAR_NOCHEAT,
	"print on the console but not onscreen when console is pulled up" );

/*
=============================================================================

    Misc stats

=============================================================================
*/

/*
==================
SCR_DrawTextLeftAlign
==================
*/
void SCR_DrawTextLeftAlign( float &y, const char *text, ... ) {
	char    string[MAX_STRING_CHARS];
	va_list argptr;
	va_start( argptr, text );
	idStr::vsnPrintf( string, sizeof( string ), text, argptr );
	va_end( argptr );
	renderSystem->DrawSmallStringExt(
		0, y + 2, string, colorWhite, true, localConsole.charSetShader );
	y += SMALLCHAR_HEIGHT + 4;
}

/*
==================
SCR_DrawTextRightAlign
==================
*/
void SCR_DrawTextRightAlign( float &y, const char *text, ... ) {
	char    string[MAX_STRING_CHARS];
	va_list argptr;
	va_start( argptr, text );
	idStr::vsnPrintf( string, sizeof( string ), text, argptr );
	va_end( argptr );

	const int length = strlen( string );
	renderSystem->DrawSmallStringExt( 635 - length * SMALLCHAR_WIDTH, y + 2,
		string, colorWhite, true, localConsole.charSetShader );
	y += SMALLCHAR_HEIGHT + 4;
}

/*
==================
SCR_DrawFPS
==================
*/
constexpr int FPS_FRAMES = 4;

float SCR_DrawFPS( float y ) {
	char      *s;
	int        w;
	static int previousTimes[FPS_FRAMES];
	static int index;
	int        i, total;
	int        fps;
	static int previous;
	int        t, frameTime;

	// don't use serverTime, because that will be drifting to
	// correct for internet lag changes, timescales, timedemos, etc
	t = Sys_Milliseconds();
	frameTime = t - previous;
	previous = t;

	previousTimes[index % FPS_FRAMES] = frameTime;
	index++;
	if ( index > FPS_FRAMES ) {
		// average multiple frames together to smooth changes out a bit
		total = 0;
		for ( i = 0; i < FPS_FRAMES; i++ ) {
			total += previousTimes[i];
		}
		if ( !total ) {
			total = 1;
		}
		fps = 10000 * FPS_FRAMES / total;
		fps = ( fps + 5 ) / 10;

		s = va( "%ifps", fps );
		w = strlen( s ) * BIGCHAR_WIDTH;

		renderSystem->DrawBigStringExt( 635 - w, idMath::FtoiFast( y ) + 2, s,
			colorWhite, true, localConsole.charSetShader );
	}

	return y + BIGCHAR_HEIGHT + 4;
}

/*
==================
SCR_DrawMemoryUsage
==================
*/
float SCR_DrawMemoryUsage( float y ) {
	memoryStats_t allocs, frees;

	Mem_GetStats( allocs );
	SCR_DrawTextRightAlign( y, "total allocated memory: %4d, %4lldkB",
		allocs.num, allocs.totalSize >> 10 );

	Mem_GetFrameStats( allocs, frees );
	SCR_DrawTextRightAlign( y,
		"frame alloc: %4d, %4lldkB  frame free: %4d, %4lldkB", allocs.num,
		allocs.totalSize >> 10, frees.num, frees.totalSize >> 10 );

	Mem_ClearFrameStats();

	return y;
}

/*
==================
SCR_DrawAsyncStats
==================
*/
float SCR_DrawAsyncStats( float y ) {
	int   i, outgoingRate, incomingRate;
	float outgoingCompression, incomingCompression;

	if ( idAsyncNetwork::server.IsActive() ) {
		SCR_DrawTextRightAlign(
			y, "server delay = %d msec", idAsyncNetwork::server.GetDelay() );
		SCR_DrawTextRightAlign( y, "total outgoing rate = %d KB/s",
			idAsyncNetwork::server.GetOutgoingRate() >> 10 );
		SCR_DrawTextRightAlign( y, "total incoming rate = %d KB/s",
			idAsyncNetwork::server.GetIncomingRate() >> 10 );

		for ( i = 0; i < MAX_ASYNC_CLIENTS; i++ ) {
			outgoingRate = idAsyncNetwork::server.GetClientOutgoingRate( i );
			incomingRate = idAsyncNetwork::server.GetClientIncomingRate( i );
			outgoingCompression =
				idAsyncNetwork::server.GetClientOutgoingCompression( i );
			incomingCompression =
				idAsyncNetwork::server.GetClientIncomingCompression( i );

			if ( outgoingRate != -1 && incomingRate != -1 ) {
				SCR_DrawTextRightAlign( y,
					"client %d: out rate = %d B/s (% -2.1f%%), in rate = %d "
					"B/s (% -2.1f%%)",
					i, outgoingRate, outgoingCompression, incomingRate,
					incomingCompression );
			}
		}

		idStr msg;
		idAsyncNetwork::server.GetAsyncStatsAvgMsg( msg );
		SCR_DrawTextRightAlign( y, "%s", msg.c_str() );

	} else if ( idAsyncNetwork::client.IsActive() ) {
		outgoingRate = idAsyncNetwork::client.GetOutgoingRate();
		incomingRate = idAsyncNetwork::client.GetIncomingRate();
		outgoingCompression = idAsyncNetwork::client.GetOutgoingCompression();
		incomingCompression = idAsyncNetwork::client.GetIncomingCompression();

		if ( outgoingRate != -1 && incomingRate != -1 ) {
			SCR_DrawTextRightAlign( y,
				"out rate = %d B/s (% -2.1f%%), in rate = %d B/s (% -2.1f%%)",
				outgoingRate, outgoingCompression, incomingRate,
				incomingCompression );
		}

		SCR_DrawTextRightAlign( y, "packet loss = %d%%, client prediction = %d",
			(int)idAsyncNetwork::client.GetIncomingPacketLoss(),
			idAsyncNetwork::client.GetPrediction() );

		SCR_DrawTextRightAlign( y, "predicted frames: %d",
			idAsyncNetwork::client.GetPredictedFrames() );
	}

	return y;
}

/*
==================
SCR_DrawSoundDecoders
==================
*/
float SCR_DrawSoundDecoders( float y ) {
	int                index, numActiveDecoders;
	soundDecoderInfo_t decoderInfo;

	index = -1;
	numActiveDecoders = 0;
	while ( ( index = soundSystem->GetSoundDecoderInfo( index, decoderInfo ) )
		!= -1 ) {
		int localTime =
			decoderInfo.current44kHzTime - decoderInfo.start44kHzTime;
		int sampleTime = decoderInfo.num44kHzSamples / decoderInfo.numChannels;
		int percent;
		if ( localTime >= sampleTime ) {
			if ( decoderInfo.looping && sampleTime > 0 ) {
				percent = ( localTime % sampleTime ) * 100 / sampleTime;
			} else {
				percent = 100;
			}
		} else {
			percent = localTime * 100 / sampleTime;
		}
		SCR_DrawTextLeftAlign( y, "%3d: %3d%% (%1.2f) %s: %s (%dkB)",
			numActiveDecoders, percent, decoderInfo.lastVolume,
			decoderInfo.format.c_str(), decoderInfo.name.c_str(),
			decoderInfo.numBytes >> 10 );
		numActiveDecoders++;
	}
	return y;
}

//=========================================================================

/*
==============
Con_Clear_f
==============
*/
static void Con_Clear_f( const idCmdArgs &args ) {
	localConsole.Clear();
}

/*
==============
Con_Dump_f
==============
*/
static void Con_Dump_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		common->Printf( "usage: conDump <filename>\n" );
		return;
	}

	idStr fileName = args.Argv( 1 );
	fileName.DefaultFileExtension( ".txt" );

	common->Printf( "Dumped console text to %s.\n", fileName.c_str() );

	localConsole.Dump( fileName.c_str() );
}

/*
==============
idConsoleLocal::Init
==============
*/
void idConsoleLocal::Init() {
	keyCatching = false;
	lastKeyEvent = -1;

	consoleField.Clear();
	consoleField.SetWidthInChars( LINE_WIDTH );

	for ( idEditField &line : historyEditLines ) {
		line.Clear();
		line.SetWidthInChars( LINE_WIDTH );
	}

	cmdSystem->AddCommand(
		"clear", Con_Clear_f, CMD_FL_SYSTEM, "clears the console" );
	cmdSystem->AddCommand( "conDump", Con_Dump_f, CMD_FL_SYSTEM,
		"dumps the console text to a file" );
}

/*
==============
idConsoleLocal::Shutdown
==============
*/
void idConsoleLocal::Shutdown() {
	cmdSystem->RemoveCommand( "clear" );
	cmdSystem->RemoveCommand( "conDump" );
}

/*
==============
LoadGraphics

Can't be combined with init, because init happens before
the renderSystem is initialized
==============
*/
void idConsoleLocal::LoadGraphics() {
	charSetShader = declManager->FindMaterial( "textures/bigchars" );
	whiteShader = declManager->FindMaterial( "_white" );
	consoleShader = declManager->FindMaterial( "console" );
}

/*
================
idConsoleLocal::Active
================
*/
bool idConsoleLocal::Active() {
	return keyCatching;
}

/*
================
idConsoleLocal::ClearNotifyLines
================
*/
void idConsoleLocal::ClearNotifyLines() {
	std::ranges::fill( times, 0 );
}

/*
================
idConsoleLocal::Close
================
*/
void idConsoleLocal::Close() {
	keyCatching = false;
	SetDisplayFraction( 0 );
	displayFrac = 0; // don't scroll to that point, go immediately
	ClearNotifyLines();
}

/*
================
idConsoleLocal::Clear
================
*/
void idConsoleLocal::Clear() {
	std::ranges::fill( text, Cell( idStr::ColorIndex( C_COLOR_CYAN ), ' ' ) );

	Bottom(); // go to end
}

/*
================
idConsoleLocal::Dump

Save the console contents out to a file
================
*/
void idConsoleLocal::Dump( const char *fileName ) {
	idFile *f = fileSystem->OpenFileWrite( fileName );
	if ( !f ) {
		common->Warning( "couldn't open %s", fileName );
		return;
	}

	bool skipEmpty = true;
	for ( int l = std::max( current - TOTAL_LINES + 1, 0 ); l <= current;
		l++ ) {
		std::string line;
		std::transform( Line( l ), Line( l ) + LINE_WIDTH,
			std::back_inserter( line ), CellChar );

		// cells nobody has printed on yet are zero
		while ( !line.empty() && (unsigned char)line.back() <= ' ' ) {
			line.pop_back();
		}

		// skip empty lines before the text
		if ( line.empty() && skipEmpty ) {
			continue;
		}
		skipEmpty = false;

		line += "\r\n";
		f->Write( line.data(), line.size() );
	}

	fileSystem->CloseFile( f );
}

/*
================
idConsoleLocal::PageUp
================
*/
void idConsoleLocal::PageUp() {
	display -= 2;
	if ( current - display >= TOTAL_LINES ) {
		display = current - TOTAL_LINES + 1;
	}
}

/*
================
idConsoleLocal::PageDown
================
*/
void idConsoleLocal::PageDown() {
	display += 2;
	if ( display > current ) {
		display = current;
	}
}

/*
================
idConsoleLocal::Top
================
*/
void idConsoleLocal::Top() {
	display = 0;
}

/*
================
idConsoleLocal::Bottom
================
*/
void idConsoleLocal::Bottom() {
	display = current;
}

/*
=============================================================================

CONSOLE LINE EDITING

==============================================================================
*/

/*
====================
KeyDownEvent

Handles history and console scrollback
====================
*/
void idConsoleLocal::KeyDownEvent( int key ) {
	// Execute F key bindings
	if ( key >= K_F1 && key <= K_F12 ) {
		idKeyInput::ExecKeyBinding( key );
		return;
	}

	// ctrl-L clears screen
	if ( key == 'l' && idKeyInput::IsDown( K_CTRL ) ) {
		Clear();
		return;
	}

	// enter finishes the line
	if ( key == K_ENTER || key == K_KP_ENTER ) {
		common->Printf( "]%s\n", consoleField.GetBuffer() );

		cmdSystem->BufferCommandText(
			CMD_EXEC_APPEND, consoleField.GetBuffer() ); // valid command
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "\n" );

		// copy line to history buffer
		historyEditLines[nextHistoryLine % COMMAND_HISTORY] = consoleField;
		nextHistoryLine++;
		historyLine = nextHistoryLine;

		consoleField.Clear();
		consoleField.SetWidthInChars( LINE_WIDTH );

		// force an update, because the command
		// may take some time
		session->UpdateScreen();
		return;
	}

	// command completion

	if ( key == K_TAB ) {
		consoleField.AutoComplete();
		return;
	}

	// command history (ctrl-p ctrl-n for unix style)

	if ( ( key == K_UPARROW )
		|| ( ( tolower( key ) == 'p' ) && idKeyInput::IsDown( K_CTRL ) ) ) {
		if ( nextHistoryLine - historyLine < COMMAND_HISTORY
			&& historyLine > 0 ) {
			historyLine--;
		}
		consoleField = historyEditLines[historyLine % COMMAND_HISTORY];
		return;
	}

	if ( ( key == K_DOWNARROW )
		|| ( ( tolower( key ) == 'n' ) && idKeyInput::IsDown( K_CTRL ) ) ) {
		if ( historyLine == nextHistoryLine ) {
			return;
		}
		historyLine++;
		consoleField = historyEditLines[historyLine % COMMAND_HISTORY];
		return;
	}

	// console scrolling
	if ( key == K_PGUP ) {
		PageUp();
		lastKeyEvent = eventLoop->Milliseconds();
		return;
	}

	if ( key == K_PGDN ) {
		PageDown();
		lastKeyEvent = eventLoop->Milliseconds();
		return;
	}

	if ( key == K_MWHEELUP ) {
		PageUp();
		return;
	}

	if ( key == K_MWHEELDOWN ) {
		PageDown();
		return;
	}

	// ctrl-home = top of console
	if ( key == K_HOME && idKeyInput::IsDown( K_CTRL ) ) {
		Top();
		return;
	}

	// ctrl-end = bottom of console
	if ( key == K_END && idKeyInput::IsDown( K_CTRL ) ) {
		Bottom();
		return;
	}

	// pass to the normal editline routine
	consoleField.KeyDownEvent( key );
}

/*
==============
Scroll
deals with scrolling text because we don't have key repeat
==============
*/
void idConsoleLocal::Scroll() {
	if ( lastKeyEvent == -1
		|| lastKeyEvent + CONSOLE_FIRSTREPEAT > eventLoop->Milliseconds() ) {
		return;
	}
	// console scrolling
	if ( idKeyInput::IsDown( K_PGUP ) ) {
		PageUp();
		return;
	}

	if ( idKeyInput::IsDown( K_PGDN ) ) {
		PageDown();
		return;
	}
}

/*
==============
SetDisplayFraction

Causes the console to start opening the desired amount.
==============
*/
void idConsoleLocal::SetDisplayFraction( float frac ) {
	finalFrac = frac;
	fracTime = com_frameTime;
}

/*
==============
UpdateDisplayFraction

Scrolls the console up or down based on conspeed
==============
*/
void idConsoleLocal::UpdateDisplayFraction() {
	if ( con_speed.GetFloat() <= 0.1f ) {
		fracTime = com_frameTime;
		displayFrac = finalFrac;
		return;
	}

	// scroll towards the destination height
	if ( finalFrac < displayFrac ) {
		displayFrac -=
			con_speed.GetFloat() * ( com_frameTime - fracTime ) * 0.001f;
		if ( finalFrac > displayFrac ) {
			displayFrac = finalFrac;
		}
		fracTime = com_frameTime;
	} else if ( finalFrac > displayFrac ) {
		displayFrac +=
			con_speed.GetFloat() * ( com_frameTime - fracTime ) * 0.001f;
		if ( finalFrac < displayFrac ) {
			displayFrac = finalFrac;
		}
		fracTime = com_frameTime;
	}
}

/*
==============
ProcessEvent
==============
*/
bool idConsoleLocal::ProcessEvent( const sysEvent_t *event, bool forceAccept ) {
	bool consoleKey;
	consoleKey = event->evType == SE_KEY
		&& ( event->evValue == Sys_GetConsoleKey( false )
			|| event->evValue == Sys_GetConsoleKey( true ) );

	// we always catch the console key event
	if ( !forceAccept && consoleKey ) {
		// ignore up events
		if ( event->evValue2 == 0 ) {
			return true;
		}

		consoleField.ClearAutoComplete();

		// a down event will toggle the destination lines
		if ( keyCatching ) {
			Close();
			Sys_GrabMouseCursor( true );
			cvarSystem->SetCVarBool( "ui_chat", false );
		} else {
			consoleField.Clear();
			keyCatching = true;
			if ( idKeyInput::IsDown( K_SHIFT ) ) {
				// if the shift key is down, don't open the console as much
				SetDisplayFraction( 0.2f );
			} else {
				SetDisplayFraction( 0.5f );
			}
			cvarSystem->SetCVarBool( "ui_chat", true );
		}
		return true;
	}

	// if we aren't key catching, dump all the other events
	if ( !forceAccept && !keyCatching ) {
		return false;
	}

	// handle key and character events
	if ( event->evType == SE_CHAR ) {
		// never send the console key as a character
		if ( event->evValue != Sys_GetConsoleKey( false )
			&& event->evValue != Sys_GetConsoleKey( true ) ) {
			consoleField.CharEvent( event->evValue );
		}
		return true;
	}

	if ( event->evType == SE_KEY ) {
		// ignore up key events
		if ( event->evValue2 == 0 ) {
			return true;
		}

		KeyDownEvent( event->evValue );
		return true;
	}

	// we don't handle things like mouse, joystick, and network packets
	return false;
}

/*
==============================================================================

PRINTING

==============================================================================
*/

/*
===============
Linefeed
===============
*/
void idConsoleLocal::Linefeed() {
	// mark time for transparent overlay
	times[current % NUM_CON_TIMES] = com_frameTime;

	x = 0;
	if ( display == current ) {
		display++;
	}
	current++;

	std::fill_n( Line( current ), LINE_WIDTH,
		Cell( idStr::ColorIndex( C_COLOR_CYAN ), ' ' ) );
}

/*
===============
PrintChar
===============
*/
void idConsoleLocal::PrintChar( int color, int c ) {
	Line( current )[x] = Cell( color, c );

	x++;
	if ( x >= LINE_WIDTH ) {
		Linefeed();
	}
}

/*
===============
WordNeedsNewLine

A word that doesn't fit the rest of the line moves to the next one, unless no
line can hold it.
===============
*/
bool idConsoleLocal::WordNeedsNewLine( const char *word ) {
	if ( x == 0 || CellChar( Line( current )[x - 1] ) > ' ' ) {
		return false; // in the middle of a word
	}

	int length = 0;
	while ( length < LINE_WIDTH && (unsigned char)word[length] > ' ' ) {
		length++;
	}

	return length != LINE_WIDTH && x + length >= LINE_WIDTH;
}

/*
================
Print

Handles cursor positioning, line wrapping, etc
================
*/
void idConsoleLocal::Print( const char *txt ) {
	int color = idStr::ColorIndex( C_COLOR_CYAN );

	while ( const int c = (unsigned char)*txt ) {
		if ( idStr::IsColor( txt ) ) {
			const int code = txt[1];
			color = idStr::ColorIndex(
				code == C_COLOR_DEFAULT ? C_COLOR_CYAN : code );
			txt += 2;
			continue;
		}

		// if we are about to print a new word, check to see
		// if we should wrap to the new line
		if ( c > ' ' && WordNeedsNewLine( txt ) ) {
			Linefeed();
		}

		txt++;

		switch ( c ) {
			case '\n': Linefeed(); break;
			case '\t': do { PrintChar( color, ' ' );
				} while ( x & 3 );
				break;
			case '\r': x = 0; break;
			default: PrintChar( color, c ); break;
		}
	}

	// mark time for transparent overlay
	times[current % NUM_CON_TIMES] = com_frameTime;
}

/*
==============================================================================

DRAWING

==============================================================================
*/

/*
================
DrawInput

Draw the editline after a ] prompt
================
*/
void idConsoleLocal::DrawInput() {
	int y, autoCompleteLength;

	y = vislines - ( SMALLCHAR_HEIGHT * 2 );

	if ( consoleField.GetAutoCompleteLength() != 0 ) {
		autoCompleteLength = strlen( consoleField.GetBuffer() )
			- consoleField.GetAutoCompleteLength();

		if ( autoCompleteLength > 0 ) {
			renderSystem->SetColor4( .8f, .2f, .2f, .45f );

			renderSystem->DrawStretchPic( 2 * SMALLCHAR_WIDTH
					+ consoleField.GetAutoCompleteLength() * SMALLCHAR_WIDTH,
				y + 2, autoCompleteLength * SMALLCHAR_WIDTH,
				SMALLCHAR_HEIGHT - 2, 0, 0, 0, 0, whiteShader );
		}
	}

	renderSystem->SetColor( idStr::ColorForIndex( C_COLOR_CYAN ) );

	renderSystem->DrawSmallChar(
		1 * SMALLCHAR_WIDTH, y, ']', localConsole.charSetShader );

	consoleField.Draw( 2 * SMALLCHAR_WIDTH, y,
		SCREEN_WIDTH - 3 * SMALLCHAR_WIDTH, true, charSetShader );
}

/*
================
DrawLine

Changes the color only when needed, currentColor is the one that is set.
================
*/
void idConsoleLocal::DrawLine( int number, int y, int &currentColor ) {
	const conCell_t *line = Line( number );

	for ( int column = 0; column < LINE_WIDTH; column++ ) {
		const conCell_t cell = line[column];
		if ( CellChar( cell ) <= ' ' ) {
			continue;
		}

		if ( CellColor( cell ) != currentColor ) {
			currentColor = CellColor( cell );
			renderSystem->SetColor( idStr::ColorForIndex( currentColor ) );
		}
		renderSystem->DrawSmallChar( ( column + 1 ) * SMALLCHAR_WIDTH, y,
			CellChar( cell ), charSetShader );
	}
}

/*
================
DrawNotify

Draws the last few lines of output transparently over the game top
================
*/
void idConsoleLocal::DrawNotify() {
	if ( con_noPrint.GetBool() ) {
		return;
	}

	int currentColor = idStr::ColorIndex( C_COLOR_WHITE );
	renderSystem->SetColor( idStr::ColorForIndex( currentColor ) );

	int v = 0;
	for ( int i = current - NUM_CON_TIMES + 1; i <= current; i++ ) {
		if ( i < 0 ) {
			continue;
		}
		int time = times[i % NUM_CON_TIMES];
		if ( time == 0 ) {
			continue;
		}
		time = com_frameTime - time;
		if ( time > con_notifyTime.GetFloat() * 1000 ) {
			continue;
		}

		DrawLine( i, v, currentColor );
		v += SMALLCHAR_HEIGHT;
	}

	renderSystem->SetColor( colorCyan );
}

/*
================
DrawSolidConsole

Draws the console with the solid background
================
*/
void idConsoleLocal::DrawSolidConsole( float frac ) {
	int lines = idMath::FtoiFast( SCREEN_HEIGHT * frac );
	if ( lines <= 0 ) {
		return;
	}

	if ( lines > SCREEN_HEIGHT ) {
		lines = SCREEN_HEIGHT;
	}

	// draw the background
	float y = frac * SCREEN_HEIGHT - 2;
	if ( y < 1.0f ) {
		y = 0.0f;
	} else {
		renderSystem->DrawStretchPic(
			0, 0, SCREEN_WIDTH, y, 0, 1.0f - displayFrac, 1, 1, consoleShader );
	}

	renderSystem->SetColor( colorCyan );
	renderSystem->DrawStretchPic(
		0, y, SCREEN_WIDTH, 2, 0, 0, 0, 0, whiteShader );
	renderSystem->SetColor( colorWhite );

	// draw the version number

	renderSystem->SetColor( idStr::ColorForIndex( C_COLOR_CYAN ) );

	idStr     version = va( "%s.%i", ENGINE_VERSION, BUILD_NUMBER );
	const int length = version.Length();

	for ( int i = 0; i < length; i++ ) {
		renderSystem->DrawSmallChar(
			SCREEN_WIDTH - ( length - i ) * SMALLCHAR_WIDTH,
			( lines - ( SMALLCHAR_HEIGHT + SMALLCHAR_HEIGHT / 2 ) ), version[i],
			localConsole.charSetShader );
	}

	// draw the text
	vislines = lines;

	// rows of text to draw
	int rows = ( lines - SMALLCHAR_WIDTH ) / SMALLCHAR_WIDTH;

	y = lines - ( SMALLCHAR_HEIGHT * 3 );

	// draw from the bottom up
	if ( display != current ) {
		// draw arrows to show the buffer is backscrolled
		renderSystem->SetColor( idStr::ColorForIndex( C_COLOR_CYAN ) );
		for ( int column = 0; column < LINE_WIDTH; column += 4 ) {
			renderSystem->DrawSmallChar( ( column + 1 ) * SMALLCHAR_WIDTH,
				idMath::FtoiFast( y ), '^', localConsole.charSetShader );
		}
		y -= SMALLCHAR_HEIGHT;
		rows--;
	}

	int row = display;

	// the line for the next message is still empty
	if ( x == 0 && display == current ) {
		row--;
	}

	int currentColor = idStr::ColorIndex( C_COLOR_WHITE );
	renderSystem->SetColor( idStr::ColorForIndex( currentColor ) );

	for ( int i = 0; i < rows; i++, y -= SMALLCHAR_HEIGHT, row-- ) {
		if ( row < 0 ) {
			break;
		}
		if ( current - row >= TOTAL_LINES ) {
			// past scrollback wrap point
			continue;
		}

		DrawLine( row, idMath::FtoiFast( y ), currentColor );
	}

	// draw the input prompt, user text, and cursor if desired
	DrawInput();

	renderSystem->SetColor( colorCyan );
}

/*
==============
Draw

ForceFullScreen is used by the editor
==============
*/
void idConsoleLocal::Draw( bool forceFullScreen ) {
	float y = 0.0f;

	if ( !charSetShader ) {
		return;
	}

	if ( forceFullScreen ) {
		// if we are forced full screen because of a disconnect,
		// we want the console closed when we go back to a session state
		Close();
		// we are however catching keyboard input
		keyCatching = true;
	}

	Scroll();

	UpdateDisplayFraction();

	if ( forceFullScreen ) {
		DrawSolidConsole( 1.0f );
	} else if ( displayFrac ) {
		DrawSolidConsole( displayFrac );
	} else {
		// only draw the notify lines if the developer cvar is set,
		// or we are a debug build
		if ( !con_noPrint.GetBool() ) {
			DrawNotify();
		}
	}

	if ( com_showFPS.GetBool() ) {
		y = SCR_DrawFPS( 0 );
	}

	if ( com_showMemoryUsage.GetBool() ) {
		y = SCR_DrawMemoryUsage( y );
	}

	if ( com_showAsyncStats.GetBool() ) {
		y = SCR_DrawAsyncStats( y );
	}

	if ( com_showSoundDecoders.GetBool() ) {
		y = SCR_DrawSoundDecoders( y );
	}
}
