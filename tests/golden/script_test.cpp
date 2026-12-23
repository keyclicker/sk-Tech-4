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
