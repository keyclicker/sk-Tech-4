// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "precompiled.h"

#include "EditFiles.h"
#include "EditMapQuery.h"
#include "EditReferences.h"
#include "EditShape.h"

/*
================
Fits

Whether a text fits to a pattern, or there is none
================
*/
static bool Fits(
	const std::optional<std::string> &pattern, std::string_view text ) {
	return !pattern || EditFiles_Matches( text, *pattern );
}

/*
================
FitsKeys

One key has to have the name and the value
================
*/
static bool FitsKeys(
	const idEditMap &map, int entity, const editEntityQuery_t &query ) {
	if ( query.key ) {
		return map.HasKey( entity, *query.key )
			&& Fits( query.value, map.Value( entity, *query.key ) );
	}
	return !query.value
		|| std::ranges::any_of( map.Keys( entity ), [&]( const auto &key ) {
			   return Fits( query.value, key.second );
		   } );
}

std::vector<int> EditMap_FindEntities(
	const idEditMap &map, const editEntityQuery_t &query ) {
	std::vector<int> found;

	for ( int i = 0; i < map.NumEntities(); i++ ) {
		if ( Fits( query.className, map.ClassName( i ) )
			&& Fits( query.name, map.NameOf( i ) ) && FitsKeys( map, i, query )
			&& ( !query.box
				|| query.box->IntersectsBounds(
					EditMap_EntityBounds( map, i ) ) ) ) {
			found.push_back( i );
		}
	}
	return found;
}

std::vector<editPrimitiveId_t> EditMap_FindPrimitives(
	const idEditMap &map, const editPrimitiveQuery_t &query ) {
	std::vector<editPrimitiveId_t> found;

	const auto fits = [&]( int entity, int primitive ) {
		if ( query.material ) {
			const std::vector<std::string> materials =
				EditMap_Materials( map, entity, primitive );
			if ( !std::ranges::any_of(
					 materials, [&]( const std::string &material ) {
						 return EditFiles_Matches( material, *query.material );
					 } ) ) {
				return false;
			}
		}
		return !query.box
			|| query.box->IntersectsBounds(
				EditMap_PrimitiveBounds( map, entity, primitive ) );
	};

	const bool isOne = query.entity != -1;
	const int  first = isOne ? query.entity : 0;
	const int  last = isOne ? query.entity : map.NumEntities() - 1;

	for ( int i = first; i <= last; i++ ) {
		for ( int j = 0; j < map.NumPrimitives( i ); j++ ) {
			if ( fits( i, j ) ) {
				found.emplace_back( i, j );
			}
		}
	}
	return found;
}

std::vector<editMention_t> EditMap_FindReferences(
	const idEditMap &map, std::string_view name ) {
	std::vector<editMention_t> found;

	for ( int i = 0; i < map.NumEntities() && !name.empty(); i++ ) {
		for ( const auto &[key, value] : map.Keys( i ) ) {
			if ( EditText_Equal( value, name ) && EditKey_IsReference( key ) ) {
				found.push_back( { i, key } );
			}
		}
	}
	return found;
}

/*
==============================================================================

    Brushes and patches in the world

==============================================================================
*/

static idVec3 ToVec3( const editVector_t &vector ) {
	return idVec3( static_cast<float>( vector[0] ),
		static_cast<float>( vector[1] ), static_cast<float>( vector[2] ) );
}

editResult_t<editBrush_t> EditMap_BrushInWorld(
	const idEditMap &map, int entity, int primitive ) {
	const idEditTransform toWorld = map.ToWorld( entity );

	return map.Brush( entity, primitive ).transform( [&]( editBrush_t brush ) {
		if ( toWorld.IsIdentity() ) {
			return brush;
		}

		for ( editSide_t &side : brush.sides ) {
			const editVector_t normal = EditVector( side.plane.Normal() );
			const double       square = EditVector_Dot( normal, normal );
			if ( square == 0.0 ) {
				continue;
			}

			// a point of the plane, and where it is in the world
			editVector_t point = normal;
			for ( double &number : point ) {
				number *= side.plane.Dist() / square;
			}
			const editVector_t turned = toWorld.Normal( normal );
			const double       dist =
				EditVector_Dot( turned, toWorld.Point( point ) );

			side.plane.SetNormal( ToVec3( turned ) );
			side.plane.SetDist( static_cast<float>( dist ) );
		}
		return brush;
	} );
}

editResult_t<editPatch_t> EditMap_PatchInWorld(
	const idEditMap &map, int entity, int primitive ) {
	const idEditTransform toWorld = map.ToWorld( entity );

	return map.Patch( entity, primitive ).transform( [&]( editPatch_t patch ) {
		for ( editPoint_t &point : patch.points ) {
			point.xyz = ToVec3( toWorld.Point( EditVector( point.xyz ) ) );
		}
		return patch;
	} );
}

idBounds EditMap_PrimitiveBounds(
	const idEditMap &map, int entity, int primitive ) {
	idBounds bounds;
	bounds.Clear();

	if ( map.IsPatch( entity, primitive ) ) {
		const auto patch = EditMap_PatchInWorld( map, entity, primitive );
		for ( const editPoint_t &point : patch->points ) {
			bounds.AddPoint( point.xyz );
		}
		return bounds;
	}

	if ( const auto brush = EditMap_BrushInWorld( map, entity, primitive ) ) {
		for ( const idFixedWinding &winding :
			EditBrush_SharpWindings( *brush ) ) {
			for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
				bounds.AddPoint( winding[i].ToVec3() );
			}
		}
	}
	return bounds;
}

idBounds EditMap_EntityBounds( const idEditMap &map, int entity ) {
	if ( map.NumPrimitives( entity ) == 0 ) {
		return idBounds( map.Origin( entity ) );
	}

	idBounds bounds;
	bounds.Clear();
	for ( int i = 0; i < map.NumPrimitives( entity ); i++ ) {
		bounds.AddBounds( EditMap_PrimitiveBounds( map, entity, i ) );
	}
	return bounds;
}

std::vector<std::string> EditMap_Materials(
	const idEditMap &map, int entity, int primitive ) {
	if ( map.IsPatch( entity, primitive ) ) {
		return { map.Patch( entity, primitive )->material };
	}

	std::vector<std::string> materials;
	if ( const auto brush = map.Brush( entity, primitive ) ) {
		for ( const editSide_t &side : brush->sides ) {
			if ( !std::ranges::contains( materials, side.material ) ) {
				materials.push_back( side.material );
			}
		}
	}
	return materials;
}
