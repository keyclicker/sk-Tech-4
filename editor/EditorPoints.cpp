// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <map>
#include <set>

#include "../edit/EditMapQuery.h"
#include "../edit/EditShape.h"
#include "EditorPoints.h"
#include "EditorSurfaces.h"

static bool Contains( const std::vector<idVec3> &places, const idVec3 &place ) {
	constexpr float SAME_PLACE = 0.1f; // as brush.reshape has it

	return std::ranges::any_of( places, [&]( const idVec3 &other ) {
		return ( other - place ).LengthSqr() <= Square( SAME_PLACE );
	} );
}

/*
==============================================================================

    Reading

==============================================================================
*/

void idEditorPoints::Add(
	editorPoint_t::kind_t kind, std::vector<idVec3> places ) {
	points.push_back( { kind, std::move( places ) } );
}

void idEditorPoints::ReadBrush(
	const editBrush_t &brush, std::vector<idVec3> &places ) {
	const editCorners_t corners = EditBrush_Corners( brush );

	for ( const editVector_t &corner : corners.places ) {
		places.emplace_back( static_cast<float>( corner[0] ),
			static_cast<float>( corner[1] ), static_cast<float>( corner[2] ) );
		Add( editorPoint_t::CORNER, { places.back() } );
	}

	// each edge is there twice, once in each direction
	std::set<std::pair<int, int>> edges;
	for ( const std::vector<int> &side : corners.sides ) {
		for ( size_t i = 0; i < side.size(); i++ ) {
			const int a = side[i];
			const int b = side[( i + 1 ) % side.size()];
			if ( edges.insert( std::minmax( a, b ) ).second ) {
				Add( editorPoint_t::EDGE, { places[a], places[b] } );
			}
		}
	}
}

void idEditorPoints::ReadPatch(
	const editPatch_t &patch, std::vector<idVec3> &places ) {
	for ( int i = 0; i < patch.width; i++ ) {
		for ( int j = 0; j < patch.height; j++ ) {
			const bool isOnCurve = i % 2 == 0 && j % 2 == 0;
			places.push_back( patch.points[i * patch.height + j].xyz );
			Add( isOnCurve ? editorPoint_t::CURVE : editorPoint_t::PULL,
				{ places.back() } );
		}
	}
}

void idEditorPoints::Follow( const idEditorLevel &level,
	const idEditorSelection &selection, bool isBusy ) {
	constexpr size_t MOST = 256; // brushes. More is a cloud, and slow

	if ( levelRevision == level.Revision()
		&& selectionRevision == selection.Revision() ) {
		return;
	}
	levelRevision = level.Revision();
	selectionRevision = selection.Revision();

	brushes.clear();
	points.clear();

	const idEditMap       &document = level.Map();
	const editorSurfaces_t surfaces = EditorSurfaces( level, selection );
	map = surfaces.map;

	if ( surfaces.brushes.size() <= MOST ) {
		for ( const editorSurfaces_t::brush_t &from : surfaces.brushes ) {
			const int entity = *document.Resolve( from.entity );
			brush_t   brush = { from.entity, from.primitive, {} };

			if ( from.isPatch ) {
				if ( const auto patch = EditMap_PatchInWorld(
						 document, entity, from.primitive ) ) {
					ReadPatch( *patch, brush.places );
				}
			} else if ( const auto shape = EditMap_BrushInWorld(
							document, entity, from.primitive ) ) {
				ReadBrush( *shape, brush.places );
			}
			brushes.push_back( std::move( brush ) );
		}
	}

	if ( !isBusy ) {
		std::erase_if( chosen, [&]( const idVec3 &place ) {
			return std::ranges::none_of( brushes, [&]( const brush_t &brush ) {
				return Contains( brush.places, place );
			} );
		} );
	}
}

/*
==============================================================================

    Choosing

==============================================================================
*/

bool idEditorPoints::IsChosen( const std::vector<idVec3> &places ) const {
	return std::ranges::all_of( places,
		[&]( const idVec3 &place ) { return Contains( chosen, place ); } );
}

idBounds idEditorPoints::ChosenBounds() const {
	idBounds bounds;
	bounds.Clear();
	for ( const idVec3 &place : chosen ) {
		bounds.AddPoint( place );
	}
	return bounds;
}

std::string idEditorPoints::Name() const {
	return chosen.size() == 1 ? "a point"
							  : std::to_string( chosen.size() ) + " points";
}

std::vector<idVec3> idEditorPoints::Hit(
	const idEditorCamera &camera, kitVec_t pixel, float scale ) const {
	constexpr float REACH = 8.0f;
	constexpr float SAME_PIXEL = 1.0f;

	const editorPoint_t *nearest = nullptr;
	kitVec_t             found;
	float                best = REACH * scale;
	for ( const editorPoint_t &point : points ) {
		const auto at = camera.Project( point.Middle() );
		if ( at && ( *at - pixel ).Length() < best ) {
			nearest = &point;
			found = *at;
			best = ( *at - pixel ).Length();
		}
	}
	if ( !nearest || !camera.IsFlat() ) {
		return nearest ? nearest->places : std::vector<idVec3>();
	}

	std::vector<idVec3> places;
	for ( const editorPoint_t &point : points ) {
		const auto at = camera.Project( point.Middle() );
		if ( at && ( *at - found ).Length() < SAME_PIXEL ) {
			places.append_range( point.places );
		}
	}
	return places;
}

std::vector<idVec3> idEditorPoints::Inside(
	const idEditorCamera &camera, const kitRect_t &rect ) const {
	std::vector<idVec3> places;
	for ( const editorPoint_t &point : points ) {
		const auto at = camera.Project( point.Middle() );
		if ( point.kind != editorPoint_t::EDGE && at && rect.Contains( *at ) ) {
			places.append_range( point.places );
		}
	}
	return places;
}

void idEditorPoints::Choose( const std::vector<idVec3> &places, bool isMore ) {
	if ( !isMore ) {
		chosen.clear();
	}
	for ( const idVec3 &place : places ) {
		if ( !Contains( chosen, place ) ) {
			chosen.push_back( place );
		}
	}
}

void idEditorPoints::Toggle( const std::vector<idVec3> &places ) {
	if ( !IsChosen( places ) ) {
		Choose( places, true );
		return;
	}
	std::erase_if( chosen,
		[&]( const idVec3 &place ) { return Contains( places, place ); } );
}

void idEditorPoints::Moved( const idVec3 &by ) {
	for ( idVec3 &place : chosen ) {
		place += by;
	}
}

std::vector<editCall_t> idEditorPoints::Calls( const idVec3 &by ) const {
	struct part_t {
		idJson              brushes = idJson::Array();
		std::vector<idVec3> places;
	};
	std::map<std::string, part_t> parts;

	for ( const brush_t &brush : brushes ) {
		std::vector<idVec3> own;
		std::ranges::copy_if( brush.places, std::back_inserter( own ),
			[&]( const idVec3 &place ) { return Contains( chosen, place ); } );
		if ( own.empty() ) {
			continue;
		}

		part_t &part = parts[brush.entity];
		part.brushes.Append( brush.primitive );
		for ( const idVec3 &place : own ) {
			if ( !Contains( part.places, place ) ) {
				part.places.push_back( place );
			}
		}
	}

	std::vector<editCall_t> calls;
	for ( const auto &[entity, part] : parts ) {
		idJson places = idJson::Array();
		for ( const idVec3 &place : part.places ) {
			places.Append( place );
		}
		calls.push_back( { "brush.reshape",
			idJson::Object( { { "map", map }, { "entity", entity },
				{ "brushes", part.brushes }, { "points", places },
				{ "by", by } } ) } );
	}
	return calls;
}

/*
==============================================================================

    What there is to see

==============================================================================
*/

void idEditorPoints::AddLines( const idEditorCamera &camera, float scale,
	const idVec3 &by, idEditorLines &lines ) const {
	constexpr kitColor_t CHOSEN = { 255, 214, 90, 255 };
	constexpr kitColor_t CORNER = { 236, 240, 238, 255 };
	constexpr kitColor_t PULL = { 104, 196, 232, 255 };
	constexpr float      HALF = 4.0f; // pixels
	constexpr float      HALF_OF_EDGE = 2.5f;

	for ( const editorPoint_t &point : points ) {
		std::vector<idVec3> before = point.places;
		for ( idVec3 &place : before ) {
			place -= by;
		}

		const idVec3 middle = point.Middle();
		const float  half =
            point.kind == editorPoint_t::EDGE ? HALF_OF_EDGE : HALF;
		const kitColor_t color = IsChosen( before ) ? CHOSEN
			: point.kind == editorPoint_t::PULL     ? PULL
													: CORNER;
		lines.Cube( middle, camera.Axis(),
			half * scale * camera.UnitsPerPixel( middle ), color );
	}
}
