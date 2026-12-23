#include "../../idlib/precompiled.h"

#include "Golden.h"

/*
==============================================================================

    Map compilers: dmap, the collision model writer and the AAS compiler

==============================================================================
*/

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

	CHECK_GOLDEN( "rooms.aas", idGolden::ReadFile( "maps/rooms.aas_figure" ) );
}
