// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <limits>
#include <numeric>

#include "precompiled.h"

#include "EditAssets.h"
#include "MapParms.h"

/*
==============================================================================

    Parameters

==============================================================================
*/

editParm_t MapParm() {
	return { .name = "map",
		.help = "like `game/a`, which is `maps/game/a.map`",
		.required = true,
		.positional = true };
}

editParm_t EntityParm() {
	return { .name = "entity",
		.help = "its name, or `#<number>` as results have it for one without "
				"a name of its own. `#0` is the world. A shell takes # for a "
				"comment, so put it in quotes",
		.required = true,
		.positional = true };
}

editParm_t EntitiesParm() {
	return { .name = "entities",
		.help = "their names, or `#<number>` in quotes as results have it for "
				"those without a name of their own",
		.type = EDIT_LIST,
		.required = true,
		.positional = true };
}

editParm_t OwnerParm() {
	return { .name = "entity",
		.help = "the entity that it is for, the world if there is none",
		.defaultValue = "#0" };
}

editParm_t BrushesParm() {
	return { .name = "brushes",
		.help = "their numbers in the entity, from 0. Patches count as well",
		.type = EDIT_LIST,
		.required = true,
		.positional = true,
		.elements = EDIT_INTEGER };
}

editParm_t SidesParm() {
	return { .name = "sides",
		.help = "only these sides of each brush, as `brush.get` numbers them. "
				"All of them if there are none",
		.type = EDIT_LIST,
		.elements = EDIT_INTEGER };
}

editParm_t BoxMinParm() {
	return { .name = "min",
		.help = "the lowest corner of a box that they touch, in the world",
		.type = EDIT_VECTOR };
}

editParm_t BoxMaxParm() {
	return { .name = "max",
		.help = "the highest corner of the box",
		.type = EDIT_VECTOR };
}

/*
==============================================================================

    What they name

==============================================================================
*/

editResult_t<std::string> MapPath( const idEditParms &parms ) {
	return idEditDocuments::Normalize( parms.GetString( "map" ) )
		.transform( []( std::string path ) {
			if ( !path.starts_with( "maps/" ) ) {
				path.insert( 0, "maps/" );
			}
			if ( !path.ends_with( ".map" ) ) {
				path += ".map";
			}
			return path;
		} );
}

editResult_t<idEditMap *> OpenMap(
	idEditSession &session, const idEditParms &parms ) {
	return MapPath( parms )
		.and_then( [&]( const std::string &path ) {
			return session.Documents().OpenAs<idEditMap>( path );
		} )
		.transform_error( []( editError_t error ) {
			if ( error.code == EDIT_NOT_FOUND ) {
				error.hint = "`sk4 file find \"maps/*.map\"` lists the maps";
			}
			return error;
		} );
}

editResult_t<int> ResolveEntity(
	const idEditMap &map, std::string_view address ) {
	return map.Resolve( address ).transform_error( []( editError_t error ) {
		if ( error.code == EDIT_NOT_FOUND ) {
			error.hint = "`sk4 entity find <map>` lists them. One without a "
						 "name is `#<number>`, and `#0` the world";
		}
		return error;
	} );
}

editResult_t<std::vector<int>> FindEntities(
	const idEditMap &map, const idEditParms &parms ) {
	std::vector<int> entities;

	for ( const std::string &address : parms.GetStrings( "entities" ) ) {
		const editResult_t<int> entity = ResolveEntity( map, address );
		if ( !entity ) {
			return std::unexpected( entity.error() );
		}
		entities.push_back( *entity );
	}

	std::ranges::sort( entities );
	entities.erase( std::ranges::unique( entities ).begin(), entities.end() );
	return entities;
}

editResult_t<std::vector<int>> FindSides(
	const idEditParms &parms, size_t numSides ) {
	if ( !parms.Has( "sides" ) ) {
		std::vector<int> all( numSides );
		std::iota( all.begin(), all.end(), 0 );
		return all;
	}

	std::vector<int> sides = parms.GetIntegers( "sides" );
	for ( const int side : sides ) {
		if ( side < 0 || side >= static_cast<int>( numSides ) ) {
			return EditFail(
				EDIT_NOT_FOUND, "there is no side " + std::to_string( side ) );
		}
	}
	return sides;
}

editResult_t<editClassTest_t> MakeClassTest( idEditSession &session ) {
	return session.Decls().transform( []( const idEditDecls *decls ) {
		return editClassTest_t( [decls]( std::string_view name ) {
			return decls->Find( DECL_ENTITYDEF, name ) != nullptr;
		} );
	} );
}

// a material without an image can still come, or never have one
editResult_t<editTextureSize_t> FindTextureSize(
	idEditSession &session, const std::string &material ) {
	return session.Decls().transform( [&]( const idEditDecls *decls ) {
		return idEditAssets( session.Documents(), *decls )
			.TextureSizeOf( material )
			.value_or( editTextureSize_t() );
	} );
}

std::optional<idBounds> FindBox( const idEditParms &parms ) {
	constexpr float FAR_AWAY = std::numeric_limits<float>::max();

	if ( !parms.Has( "min" ) && !parms.Has( "max" ) ) {
		return std::nullopt;
	}
	return idBounds( parms.Has( "min" )
			? parms.GetVector( "min" )
			: idVec3( -FAR_AWAY, -FAR_AWAY, -FAR_AWAY ),
		parms.Has( "max" ) ? parms.GetVector( "max" )
						   : idVec3( FAR_AWAY, FAR_AWAY, FAR_AWAY ) );
}

/*
==============================================================================

    Results

==============================================================================
*/

idJson ToJson( const idBounds &bounds ) {
	if ( bounds.IsCleared() ) {
		return {};
	}
	return idJson::Object( { { "min", bounds[0] }, { "max", bounds[1] } } );
}

idJson ToJson( const idEditMap &map, const std::vector<editMention_t> &list ) {
	idJson json = idJson::Array();

	for ( const editMention_t &mention : list ) {
		json.Append( idJson::Object( {
			{ "entity", map.Address( mention.entity ) },
			{ "key", mention.key },
		} ) );
	}
	return json;
}

/*
==============================================================================

    Transformations

==============================================================================
*/

static editParms_t WithAbout( editParms_t parms ) {
	parms.push_back( { .name = "about",
		.help = "the point in the world that stays where it is, the middle of "
				"them all if there is none",
		.type = EDIT_VECTOR } );
	return parms;
}

static editParms_t WithLock( editParms_t parms ) {
	parms.push_back( { .name = "lockTextures",
		.help = "textures of brushes go with them, or with false they stay "
				"where they are in the world. Brushes in the format of Quake "
				"can't lock them",
		.type = EDIT_BOOL,
		.defaultValue = true } );
	return parms;
}

editParms_t WithMoveParms( editParms_t parms ) {
	parms.push_back( { .name = "by",
		.help = "how far, in the world",
		.type = EDIT_VECTOR,
		.required = true } );
	return WithLock( std::move( parms ) );
}

editParms_t WithRotateParms( editParms_t parms ) {
	parms.push_back( { .name = "degrees",
		.help = "counterclockwise if the axis points at you, so about the "
				"default axis it turns from x to y",
		.type = EDIT_NUMBER,
		.required = true } );
	parms.push_back( { .name = "axis",
		.help = "a direction in the world",
		.type = EDIT_VECTOR,
		.defaultValue = idVec3( 0.0f, 0.0f, 1.0f ) } );
	return WithLock( WithAbout( std::move( parms ) ) );
}

editParms_t WithScaleParms( editParms_t parms ) {
	parms.push_back( { .name = "factors",
		.help = "one for each axis of the world. -1 mirrors, 0 is an error",
		.type = EDIT_VECTOR,
		.required = true } );
	return WithLock( WithAbout( std::move( parms ) ) );
}

static idVec3 FindPivot( const idEditParms &parms, const idBounds &bounds ) {
	return parms.Has( "about" ) ? parms.GetVector( "about" )
		: bounds.IsCleared()    ? vec3_origin
								: bounds.GetCenter();
}

editResult_t<idEditTransform> FindMove(
	const idEditParms &parms, const idBounds & ) {
	return idEditTransform::Move( parms.GetVector( "by" ) );
}

editResult_t<idEditTransform> FindRotation(
	const idEditParms &parms, const idBounds &bounds ) {
	const idVec3 axis = parms.GetVector( "axis" );
	if ( axis == vec3_origin ) {
		return EditFail( EDIT_INVALID_PARAMETER, "\"axis\" has no direction" );
	}
	return idEditTransform::Rotate(
		axis, parms.GetNumber( "degrees" ), FindPivot( parms, bounds ) );
}

editResult_t<idEditTransform> FindScale(
	const idEditParms &parms, const idBounds &bounds ) {
	return idEditTransform::Scale(
		parms.GetVector( "factors" ), FindPivot( parms, bounds ) );
}
