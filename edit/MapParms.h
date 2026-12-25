// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "EditMap.h"
#include "EditMapCheck.h"
#include "EditSession.h"

/*
==============================================================================

    What the operations on maps have in common

    Their parameters, and places and addresses in their results. A place is
    always in the world.

==============================================================================
*/

editParm_t MapParm();
editParm_t EntityParm();
editParm_t EntitiesParm();
// the `entity` that gets a new brush or patch, the world by default
editParm_t OwnerParm();
// numbers of brushes and patches in the entity
editParm_t BrushesParm();
// `sides` of these brushes, all of them if there are none
editParm_t SidesParm();
// `min` and `max` of a search
editParm_t BoxMinParm();
editParm_t BoxMaxParm();

// The map that `map` names: `game/a` is `maps/game/a.map`
editResult_t<std::string> MapPath( const idEditParms &parms );
editResult_t<idEditMap *> OpenMap(
	idEditSession &session, const idEditParms &parms );

// the entity with a name or a number
editResult_t<int> ResolveEntity(
	const idEditMap &map, std::string_view address );

// Call a function with the map and the entity that `map` and `entity` name. It
// returns a result of its own
template<class function_t>
editResult_t<idJson> WithEntity( idEditSession &session,
	const idEditParms &parms, const function_t &function ) {
	return OpenMap( session, parms ).and_then( [&]( idEditMap *map ) {
		return ResolveEntity( *map, parms.GetString( "entity" ) )
			.and_then( [&]( int entity ) { return function( *map, entity ); } );
	} );
}

// the entities that `entities` names, each once and in the order of the file
editResult_t<std::vector<int>> FindEntities(
	const idEditMap &map, const idEditParms &parms );

// Whether the game or the project has an entityDef. Good until the decls change
editResult_t<editClassTest_t> MakeClassTest( idEditSession &session );

// How large the texture of a material is on a new brush or patch
editResult_t<editTextureSize_t> FindTextureSize(
	idEditSession &session, const std::string &material );

// The sides that `sides` names, or all, of a brush with so many
editResult_t<std::vector<int>> FindSides(
	const idEditParms &parms, size_t numSides );

// Nothing without `min` and `max`. One of them alone leaves the other side open
std::optional<idBounds> FindBox( const idEditParms &parms );

// null if they are cleared
idJson ToJson( const idBounds &bounds );
idJson ToJson( const idEditMap &map, const std::vector<editMention_t> &list );

/*
==============================================================================

    Moving, turning and scaling

    A noun that can do it adds these parameters to its own, and gives the
    bounds of what it works on: their middle is the point that stays where it
    is if `about` names no other.

==============================================================================
*/

using editParms_t = std::vector<editParm_t>;

editParms_t WithMoveParms( editParms_t parms );
editParms_t WithRotateParms( editParms_t parms );
editParms_t WithScaleParms( editParms_t parms );

using editFindTransform_t = editResult_t<idEditTransform> ( * )(
	const idEditParms &parms, const idBounds &bounds );

editResult_t<idEditTransform> FindMove(
	const idEditParms &parms, const idBounds &bounds );
editResult_t<idEditTransform> FindRotation(
	const idEditParms &parms, const idBounds &bounds );
editResult_t<idEditTransform> FindScale(
	const idEditParms &parms, const idBounds &bounds );
