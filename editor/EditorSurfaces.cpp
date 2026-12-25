// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <map>
#include <numeric>

#include "EditorSurfaces.h"

static bool IsOfKind(
	const editorSurfaces_t::brush_t &brush, editorSurfaces_t::kind_t kind ) {
	return kind == editorSurfaces_t::ALL
		|| brush.isPatch == ( kind == editorSurfaces_t::PATCHES );
}

bool editorSurfaces_t::Has( kind_t kind ) const {
	return std::ranges::any_of( brushes,
		[&]( const brush_t &brush ) { return IsOfKind( brush, kind ); } );
}

std::string editorSurfaces_t::Name() const {
	const size_t num = std::accumulate( brushes.begin(), brushes.end(),
		size_t( 0 ), []( size_t sum, const brush_t &brush ) {
			return sum + std::max( size_t( 1 ), brush.sides.size() );
		} );
	if ( num != 1 ) {
		return std::to_string( num ) + " surfaces";
	}
	return brushes[0].isPatch      ? "a patch"
		: brushes[0].sides.empty() ? "a brush"
								   : "a face";
}

/*
================
editorSurfaces_t::Calls

One for all whole brushes of an entity, and one for each that has only some of
its sides
================
*/
std::vector<editCall_t> editorSurfaces_t::Calls(
	std::string_view operation, const idJson &parms, kind_t kind ) const {
	std::vector<editCall_t>       calls;
	std::map<std::string, idJson> whole;

	// both have their numbers in one list, but not the same name for it
	const char *const list =
		operation.starts_with( "patch." ) ? "patches" : "brushes";
	const auto toCall = [&]( const std::string &entity, idJson primitives ) {
		idJson all = parms;
		all.Set( "map", map );
		all.Set( "entity", entity );
		all.Set( list, std::move( primitives ) );
		return editCall_t{ std::string( operation ), std::move( all ) };
	};

	for ( const brush_t &brush : brushes ) {
		if ( !IsOfKind( brush, kind ) ) {
			continue;
		}
		if ( brush.sides.empty() ) {
			whole.try_emplace( brush.entity, idJson::Array() )
				.first->second.Append( brush.primitive );
			continue;
		}

		idJson sides = idJson::Array();
		for ( const int side : brush.sides ) {
			sides.Append( side );
		}
		calls.push_back(
			toCall( brush.entity, idJson::Array( { brush.primitive } ) ) );
		calls.back().parms.Set( "sides", std::move( sides ) );
	}
	for ( auto &[entity, primitives] : whole ) {
		calls.push_back( toCall( entity, std::move( primitives ) ) );
	}
	return calls;
}

editorSurfaces_t EditorSurfaces(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	const idEditMap &map = level.Map();
	editorSurfaces_t surfaces = { .map = level.Path() };

	// by the place, so that a brush is there once with all its sides
	std::map<editorPlace_t, std::vector<int>> places;
	for ( const editorItem_t &item : selection.Items() ) {
		const int index = map.IndexOf( item.id );
		if ( index == -1 ) {
			continue;
		}
		if ( item.IsEntity() ) {
			for ( int i = 0; i < map.NumPrimitives( index ); i++ ) {
				places.try_emplace( { index, i } );
			}
			continue;
		}
		std::vector<int> &sides = places[{ index, item.primitive }];
		if ( item.IsFace() && !map.IsPatch( index, item.primitive ) ) {
			sides.push_back( item.side );
		}
	}

	for ( const auto &[place, sides] : places ) {
		surfaces.brushes.push_back( { .entity = map.Address( place.entity ),
			.primitive = place.primitive,
			.isPatch = map.IsPatch( place.entity, place.primitive ),
			.sides = sides } );
	}
	return surfaces;
}
