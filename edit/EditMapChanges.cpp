// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditReferences.h"

/*
================
ReadOrigin

The game takes 0 for what it can't read, here it is a mistake
================
*/
static std::optional<idVec3> ReadOrigin( const std::string &value ) {
	std::istringstream stream( value );
	idVec3             origin;

	stream.imbue( std::locale::classic() );
	stream >> origin.x >> origin.y >> origin.z;
	if ( stream.fail() || !( stream >> std::ws ).eof() ) {
		return std::nullopt;
	}
	return origin;
}

/*
================
SetOriginKey
================
*/
static editResult_t<void> SetOriginKey(
	idEditMap &map, int entity, const std::string &value ) {
	const std::optional<idVec3> origin = ReadOrigin( value );
	if ( !origin ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"an origin is three numbers, not \"" + value + "\"", map.Name() );
	}

	// the number is the same, but spelled as it was given
	return map.SetOrigin( entity, *origin ).and_then( [&] {
		return map.SetKey( entity, "origin", value );
	} );
}

editResult_t<editRename_t> EditMap_SetKeys(
	idEditMap &map, int entity, const editKeys_t &keys ) {
	editRename_t rename;

	for ( const auto &[key, value] : keys ) {
		editResult_t<void> done;

		if ( EditText_Equal( key, "origin" ) ) {
			done = SetOriginKey( map, entity, value );
		} else if ( EditText_Equal( key, "name" )
			&& value != map.NameOf( entity ) ) {
			done = map.RenameEntity( entity, value )
					   .transform( [&]( editRename_t renamed ) {
						   rename = std::move( renamed );
					   } );
		} else {
			done = map.SetKey( entity, key, value );
		}

		if ( !done ) {
			return std::unexpected( std::move( done.error() ) );
		}
	}
	return rename;
}

editResult_t<void> EditMap_RemoveKeys(
	idEditMap &map, int entity, std::span<const std::string> keys ) {
	for ( const std::string &key : keys ) {
		editResult_t<void> done;

		if ( EditText_Equal( key, "origin" ) && entity != 0
			&& map.HasKey( entity, key ) ) {
			done = map.SetOrigin( entity, vec3_origin );
		}
		if ( done ) {
			done = map.RemoveKey( entity, key );
		}
		if ( !done ) {
			return done;
		}
	}
	return {};
}

/*
================
MoveFromWorld

The world has its origin at 0, and MovePrimitives knows the way to the others
================
*/
static editResult_t<int> MoveFromWorld(
	idEditMap &map, int primitive, int entity ) {
	return entity == 0
		? primitive
		: map.MovePrimitives( 0, std::span( &primitive, 1 ), entity );
}

editResult_t<int> EditMap_AddBrushInWorld(
	idEditMap &map, int entity, const editBrush_t &brush ) {
	return map.AddBrush( 0, brush ).and_then( [&]( int primitive ) {
		return MoveFromWorld( map, primitive, entity );
	} );
}

editResult_t<int> EditMap_AddPatchInWorld(
	idEditMap &map, int entity, const editPatch_t &patch ) {
	return map.AddPatch( 0, patch ).and_then( [&]( int primitive ) {
		return MoveFromWorld( map, primitive, entity );
	} );
}
