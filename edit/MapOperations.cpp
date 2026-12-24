// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <map>

#include "precompiled.h"

#include "EditAssets.h"
#include "EditMapCheck.h"
#include "EditMapQuery.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    A map as a whole

==============================================================================
*/

static editResult_t<idJson> MapCreate(
	idEditSession &session, const idEditParms &parms ) {
	return MapPath( parms )
		.and_then( [&]( const std::string &path ) {
			return session.Documents().Create(
				path, idEditMap::New()->Text().Bytes() );
		} )
		.transform( []( const idEditDocument *document ) {
			return idJson::Object( { { "map", document->Name() } } );
		} );
}

/*
================
CountsToJson
================
*/
static idJson CountsToJson( const std::map<std::string, int> &counts ) {
	idJson json = idJson::Object();

	for ( const auto &[name, count] : counts ) {
		json.Set( idJson( name ).GetUTF8(), count );
	}
	return json;
}

/*
================
MapInfo
================
*/
static editResult_t<idJson> MapInfo(
	idEditSession &session, const idEditParms &parms ) {
	return OpenMap( session, parms ).transform( []( const idEditMap *map ) {
		std::map<std::string, int> classes;
		std::map<std::string, int> materials;
		int                        numBrushes = 0;
		int                        numPatches = 0;
		idBounds                   bounds;
		bounds.Clear();

		for ( int i = 0; i < map->NumEntities(); i++ ) {
			classes[std::string( map->ClassName( i ) )]++;

			for ( int j = 0; j < map->NumPrimitives( i ); j++ ) {
				( map->IsPatch( i, j ) ? numPatches : numBrushes )++;
				bounds.AddBounds( EditMap_PrimitiveBounds( *map, i, j ) );

				for ( const std::string &material :
					EditMap_Materials( *map, i, j ) ) {
					materials[material]++;
				}
			}
		}

		return idJson::Object( {
			{ "map", map->Name() },
			{ "version", map->Version() },
			{ "entities", map->NumEntities() },
			{ "brushes", numBrushes },
			{ "patches", numPatches },
			{ "bounds", ToJson( bounds ) },
			{ "classes", CountsToJson( classes ) },
			{ "materials", CountsToJson( materials ) },
		} );
	} );
}

/*
================
FindingToJson
================
*/
static idJson FindingToJson(
	const idEditMap &map, const editFinding_t &finding ) {
	idJson json = idJson::Object( {
		{ "severity", EditFinding_IsError( finding ) ? "error" : "warning" },
		{ "code", finding.code },
		{ "message", finding.message },
	} );

	if ( finding.entity != -1 ) {
		json.Set( "entity", map.Address( finding.entity ) );
		json.Set( "line", finding.line );
	}
	if ( finding.primitive != -1 ) {
		json.Set( "brush", finding.primitive );
	}
	if ( finding.side != -1 ) {
		json.Set( "side", finding.side );
	}
	return json;
}

/*
================
MapCheck
================
*/
static editResult_t<idJson> MapCheck(
	idEditSession &session, const idEditParms &parms ) {
	const auto isClass = MakeClassTest( session );
	if ( !isClass ) {
		return std::unexpected( isClass.error() );
	}

	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}
	const idEditAssets assets( session.Documents(), **decls );
	const auto         isMaterial = [&]( const std::string &name ) {
        return assets.Exists(
            assets.Resolve( EditAsset_Make( "material", name ) ) );
	};

	return OpenMap( session, parms ).transform( [&]( const idEditMap *map ) {
		std::vector<editFinding_t> findings =
			EditMap_Check( *map, *isClass, isMaterial );
		const auto numErrors =
			std::ranges::count_if( findings, EditFinding_IsError );

		// what matters first
		std::ranges::stable_partition( findings, EditFinding_IsError );

		idJson list = idJson::Array();
		for ( const editFinding_t &finding : findings ) {
			list.Append( FindingToJson( *map, finding ) );
		}
		return idJson::Object( {
			{ "errors", numErrors },
			{ "warnings", findings.size() - numErrors },
			{ "findings", list },
		} );
	} );
}

/*
================
Map_AddOperations
================
*/
void Map_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "map.create",
		.help = "Make a map with nothing in it but the world, the entity #0.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = MapCreate,
	} );

	table.Add( {
		.name = "map.info",
		.help = "Count what is in a map: entities by class, brushes and "
				"patches, those that use a material. `bounds` is where they "
				"are.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = MapInfo,
	} );

	table.Add( {
		.name = "map.check",
		.help = "Look for mistakes in a map. An error is what the compiler or "
				"the game can't cope with, a warning can be meant so: a key "
				"that names a missing entity is one, and maps that shipped "
				"have dozens. Finding some is no failure. Leaks are "
				"for the compiler to find.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = MapCheck,
	} );
}
