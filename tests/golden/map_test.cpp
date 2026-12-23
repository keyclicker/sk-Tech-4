#include "../../idlib/precompiled.h"

#include "Golden.h"

/*
==============================================================================

    Map compilers: dmap, the collision model writer and the AAS compiler

==============================================================================
*/

/*
================
DropDummy

The first edge and the first face of an AAS file mean nothing and are
written with whatever is in the memory, docs/known-bugs.md
================
*/
static void DropDummy( idStr &aas, const char *list ) {
	const int start = aas.Find( list );
	const int line = start < 0 ? -1 : aas.Find( "\n\t0 (", true, start );

	CHECK( line > 0 );
	if ( line > 0 ) {
		const int end = aas.Find( '\n', line + 1 );
		aas = aas.Left( line ) + aas.Right( aas.Length() - end );
	}
}

/*
================
DropMemory

The collision model says how many bytes it takes, pointers included
================
*/
static void DropMemory( idStr &cm, const char *comment ) {
	for ( int at = 0; ( at = cm.Find( comment, true, at ) ) >= 0; ) {
		at += strlen( comment );
		const int end = cm.Find( " {", true, at );
		cm = cm.Left( at ) + cm.Right( cm.Length() - end );
	}
}

TEST( map, compile ) {
	idGolden::CompileMap( "rooms" );

	CHECK_GOLDEN( "rooms.proc", idGolden::ReadFile( "maps/rooms.proc" ) );

	idStr cm = idGolden::ReadFile( "maps/rooms.cm" );
	DropMemory( cm, "/* polygonMemory = */" );
	DropMemory( cm, "/* brushMemory = */" );
	CHECK_GOLDEN( "rooms.cm", cm );

	idStr aas = idGolden::ReadFile( "maps/rooms.aas_figure" );
	DropDummy( aas, "edges " );
	DropDummy( aas, "faces " );
	CHECK_GOLDEN( "rooms.aas", aas );
}
