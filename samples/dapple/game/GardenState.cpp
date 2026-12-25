// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenGame.h"

/*
==============================================================================

    The game in JSON

    For `game.state` and `game.get` of sk4, and for the robot in a browser. It
    says where on the screen things are, so a program can play with the mouse.

==============================================================================
*/

static idJson ToJson( const idVec2 &screen ) {
	return idJson::Array( { screen.x, screen.y } );
}

static const char *WishName( gardenWish_t wish ) {
	switch ( wish ) {
		case gardenWish_t::SUN: return "sun";
		case gardenWish_t::SHADE: return "shade";
		case gardenWish_t::NONE: break;
	}
	return "nothing";
}

/*
================
idGardenGame::PieceToJson
================
*/
idJson idGardenGame::PieceToJson( const gardenPiece_t &piece ) const {
	const int index = static_cast<int>( &piece - garden.Pieces().data() );

	return idJson::Object( {
		{ "name", piece.name },
		{ "kind", piece.kind->name },
		{ "cell", idJson::Array( { piece.cell.x, piece.cell.y } ) },
		{ "wants", WishName( piece.kind->wish ) },
		{ "happy", piece.IsHappy() },
		{ "grown", piece.isGrown },
		{ "movable", piece.kind->isMovable },
		{ "screen", ToJson( PieceOnScreen( index ) ) },
	} );
}

std::optional<idJson> idGardenGame::PieceState( const char *name ) const {
	for ( const gardenPiece_t &piece : garden.Pieces() ) {
		if ( piece.name == name ) {
			return PieceToJson( piece );
		}
	}
	return std::nullopt;
}

/*
================
idGardenGame::State
================
*/
idJson idGardenGame::State() const {
	if ( !IsPlaying() ) {
		return idJson::Object( { { "map", idJson() } } );
	}

	idJson pieces = idJson::Array();
	for ( const gardenPiece_t &piece : garden.Pieces() ) {
		pieces.Append( PieceToJson( piece ) );
	}

	// the middle of each cell on the ground, row by row
	idJson cells = idJson::Array();
	for ( int i = 0; i < garden.Size() * garden.Size(); i++ ) {
		const gardenCell_t cell = { i % garden.Size(), i / garden.Size() };
		cells.Append(
			ToJson( camera.Project( garden.Place( cell ) * GARDEN_CELL ) ) );
	}

	// the path of the sun, from morning to evening
	constexpr int STEPS = 20;
	idJson        path = idJson::Array();
	for ( int i = 0; i <= STEPS; i++ ) {
		const float part = static_cast<float>( i ) / STEPS;
		path.Append( ToJson(
			camera.Project( garden.SunPosition( part ) * GARDEN_CELL ) ) );
	}

	return idJson::Object( {
		{ "map", va( "garden_%d", level ) },
		{ "tic", numTics },
		{ "time", time },
		{ "level", level },
		{ "levels", shown.numLevels },
		{ "open", shown.numOpen },
		{ "sun", garden.Sun() },
		{ "sunScreen",
			ToJson( camera.Project( garden.SunPosition() * GARDEN_CELL ) ) },
		{ "sunPath", path },
		{ "size", garden.Size() },
		{ "cells", cells },
		{ "wishes", garden.NumWishes() },
		{ "happy", garden.NumHappy() },
		{ "won", isWon },
		{ "canUndo", garden.CanUndo() },
		{ "solution", garden.Settings().GetString( "solution" ) },
		{ "pieces", pieces },
	} );
}
