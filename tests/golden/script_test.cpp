#include "../../idlib/precompiled.h"

#include "Golden.h"

/*
==============================================================================

    Script compiler and interpreter, with script/language.script

==============================================================================
*/

/*
================
OfFile

The lines of a disassembly that come from one script, without its name
================
*/
static idStr OfFile( const idStr &disassembly, const char *script ) {
	const idStr start = va( "%s(", script );
	idStr       text;

	for ( int from = 0, to; from < disassembly.Length(); from = to + 1 ) {
		to = disassembly.Find( '\n', from );
		if ( to < 0 ) {
			to = disassembly.Length();
		}

		const idStr line = disassembly.Mid( from, to - from );
		if ( !line.Cmpn( start, start.Length() ) ) {
			text += line.Mid( start.Length(), line.Length() );
			text += "\n";
		}
	}
	return text;
}

TEST( script, bytecode ) {
	// the stack is laid out in steps of a pointer
	if ( !idGolden::IS_64_BIT ) {
		return;
	}

	idGolden::Command( "disasmScript\n" );

	CHECK_GOLDEN( "bytecode.txt",
		OfFile( idGolden::ReadFile( "script/disasm.txt" ),
			"script/language.script" ) );
}

TEST( script, run ) {
	idGolden::PlayMap( "rooms" );

	idGolden::BeginLog();
	idGolden::Command( "script language_test()\n" );
	idGolden::Frames( 120 );
	const idStr log = idGolden::EndLog();

	CHECK( log.Find( "language_test done" ) >= 0 );
	CHECK_GOLDEN( "language.txt", log );
}

TEST( script, events ) {
	idGolden::PlayMap( "rooms" );

	idGolden::BeginLog();
	idGolden::Command( "script events_test()\n" );
	idGolden::Frames( 60 );
	const idStr log = idGolden::EndLog();

	CHECK( log.Find( "events_test done" ) >= 0 );
	CHECK_GOLDEN( "events.txt", log );
}

TEST( script, waitingEventsAreSaved ) {
	idGolden::PlayMap( "rooms" );

	// a game with a function from the console in it can't be loaded
	idGolden::Command(
		"spawn test_trigger name events_start call events_wait\n" );
	idGolden::Command( "trigger events_start\n" );
	idGolden::Frames( 30 );
	idGolden::Command( "saveGame events\n" );

	idGolden::BeginLog();
	idGolden::Frames( 90 );
	const idStr played = idGolden::EndLog();
	CHECK_GOLDEN( "events-later.txt", played );

	idGolden::ChangeMap( "loadGame events\n" );

	idGolden::BeginLog();
	idGolden::Frames( 90 );
	CHECK_SAME_TEXT( idGolden::EndLog(), played );
}

TEST( script, limits ) {
	idGolden::PlayMap( "rooms" );

	idGolden::BeginLog();
	idGolden::Command( "script limits_test()\n" );
	idGolden::Frames( 2 );
	const idStr log = idGolden::EndLog();

	CHECK( log.Find( "limits_test done" ) >= 0 );
	CHECK_GOLDEN( "limits.txt", log );
}

TEST( script, overflowEndsTheGame ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Command( "script limits_overflow()\n" );

	idGolden::BeginLog();
	idGolden::Frames( 5 );
	CHECK( idGolden::EndLog().Find( "call stack overflow" ) >= 0 );
}

// a function from the console is not in the scripts of the next game
TEST( script, saveWithConsoleScript ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Command( "script sys.wait( 100 )\n" );
	idGolden::Frames( 5 );
	idGolden::Command( "saveGame console\n" );

	// the level starts over
	idGolden::BeginLog();
	idGolden::ChangeMap( "loadGame console\n" );
	idGolden::Frames( 1 );
	const idStr log = idGolden::EndLog();
	CHECK( log.Find( "script 'console' of the saved game" ) >= 0 );
	CHECK( log.Find( "Game Map Init ---" ) >= 0 );
}
