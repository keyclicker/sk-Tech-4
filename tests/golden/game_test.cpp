#include "../../idlib/precompiled.h"

#include "../../framework/KeyInput.h"

#include "Golden.h"

/*
==============================================================================

    A running game: physics of boxes and a ragdoll, a mover, a monster on
    its way through the AAS, a player that walks and shoots

==============================================================================
*/

/*
================
ExpectedFile

base and d3xp are not the same game
================
*/
static const char *ExpectedFile( const char *name ) {
	return va( "%s-%s", idGolden::Game(), name );
}

/*
================
Hold
================
*/
static void Hold( int key, int frames ) {
	idGolden::Key( key, true );
	idGolden::Frames( frames );
	idGolden::Key( key, false );
}

TEST( game, simulation ) {
	idGolden::PlayMap( "rooms" );

	idGolden::Frames( 60 );
	CHECK_GOLDEN( ExpectedFile( "simulation-1.txt" ), idGolden::GameState() );

	idGolden::Frames( 240 );
	CHECK_GOLDEN( ExpectedFile( "simulation-2.txt" ), idGolden::GameState() );

	idGolden::Frames( 600 );
	CHECK_GOLDEN( ExpectedFile( "simulation-3.txt" ), idGolden::GameState() );
}

TEST( game, player ) {
	for ( const char *command : { "bind w _forward", "bind d _moveright",
			  "bind c _movedown", "bind SPACE _moveup", "bind LEFTARROW _left",
			  "bind CTRL _attack" } ) {
		idGolden::Command( command );
	}
	idGolden::PlayMap( "rooms" );

	Hold( 'w', 60 );
	Hold( K_LEFTARROW, 20 );
	Hold( K_SPACE, 30 );
	Hold( 'c', 30 );
	Hold( 'd', 20 );
	CHECK_GOLDEN( ExpectedFile( "player-1.txt" ), idGolden::GameState() );

	Hold( K_CTRL, 150 );
	CHECK_GOLDEN( ExpectedFile( "player-2.txt" ), idGolden::GameState() );
}

/*
================
Entities

A dump of the state without the lines after the entities: the random seed
is not the same after a load, docs/known-bugs.md
================
*/
static idStr Entities( const idStr &state ) {
	return state.Left( state.Find( "random " ) );
}

TEST( game, saveAndLoad ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Frames( 200 );

	idGolden::Command( "saveGame test\n" );
	const idStr saved = idGolden::GameState();
	idGolden::Frames( 200 );
	const idStr played = idGolden::GameState();

	idGolden::ChangeMap( "loadGame test\n" );
	const idStr loaded = idGolden::GameState();
	idGolden::Frames( 200 );
	const idStr playedAgain = idGolden::GameState();

	CHECK_GOLDEN( ExpectedFile( "saved.txt" ), saved );
	CHECK_GOLDEN( ExpectedFile( "played.txt" ), played );

	// d3xp has two more beams after every load, docs/known-bugs.md
	if ( !idStr::Cmp( idGolden::Game(), "d3xp" ) ) {
		CHECK_GOLDEN( "d3xp-loaded.txt", loaded );
		CHECK_GOLDEN( "d3xp-played-again.txt", playedAgain );
		return;
	}

	// the loaded game goes on like the one that was saved
	CHECK_SAME_TEXT( Entities( loaded ), Entities( saved ) );
	CHECK_SAME_TEXT( Entities( playedAgain ), Entities( played ) );
}
