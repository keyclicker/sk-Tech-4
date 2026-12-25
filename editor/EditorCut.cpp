// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <map>

#include "../edit/EditMapQuery.h"
#include "../edit/EditShape.h"
#include "EditorCut.h"
#include "EditorHandles.h"
#include "EditorSurfaces.h"

bool idEditorCut::Take(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	const idEditMap       &document = level.Map();
	const editorSurfaces_t surfaces = EditorSurfaces( level, selection );

	map = surfaces.map;
	bounds = level.Bounds( selection );
	brushes.clear();
	for ( const editorSurfaces_t::brush_t &from : surfaces.brushes ) {
		if ( from.isPatch ) {
			continue;
		}
		if ( auto shape = EditMap_BrushInWorld( document,
				 *document.Resolve( from.entity ), from.primitive ) ) {
			brushes.push_back(
				{ from.entity, from.primitive, *std::move( shape ) } );
		}
	}
	return !brushes.empty();
}

idVec3 idEditorCut::OnPaper( idVec3 point, float grid ) const {
	for ( int i = 0; i < 3; i++ ) {
		point[i] = EditorSnap_Round( point[i], grid );
	}
	return point - paper.Normal() * paper.Distance( point );
}

void idEditorCut::Begin(
	const idPlane &newPaper, const idVec3 &point, float grid ) {
	paper = newPaper;
	from = to = OnPaper( point, grid );
}

void idEditorCut::Draw( const idVec3 &point, float grid ) {
	to = OnPaper( point, grid );
}

bool idEditorCut::IsLine() const {
	constexpr float SHORTEST = 0.1f;
	return ( to - from ).Length() >= SHORTEST;
}

idPlane idEditorCut::Plane() const {
	idVec3 right = ( to - from ).Cross( paper.Normal() );
	right.Normalize();

	idPlane plane( right, 0.0f );
	plane.FitThroughPoint( from );
	return plane;
}

std::vector<const idEditorCut::brush_t *> idEditorCut::Hit() const {
	std::vector<const brush_t *> hit;
	if ( IsLine() ) {
		const idPlane plane = Plane();
		for ( const brush_t &brush : brushes ) {
			if ( EditBrush_TestCut( brush.shape, plane ) == editCut_t::CUT ) {
				hit.push_back( &brush );
			}
		}
	}
	return hit;
}

std::vector<editCall_t> idEditorCut::Calls( editorKeep_t keep ) const {
	static constexpr const char *KEEP[] = { "both", "behind", "front" };

	std::map<std::string, idJson> primitives;
	for ( const brush_t *brush : Hit() ) {
		primitives.try_emplace( brush->entity, idJson::Array() )
			.first->second.Append( brush->primitive );
	}

	std::vector<editCall_t> calls;
	calls.reserve( primitives.size() );
	for ( auto &[entity, numbers] : primitives ) {
		calls.push_back( { "brush.clip",
			idJson::Object( { { "map", map }, { "entity", entity },
				{ "brushes", std::move( numbers ) },
				{ "normal", Plane().Normal() }, { "through", from },
				{ "keep", KEEP[static_cast<int>( keep )] } } ) } );
	}
	return calls;
}

std::string idEditorCut::Text() const {
	const size_t num = Hit().size();
	return num == 0 ? "The line goes past the brushes"
		: num == 1  ? "Cut a brush"
					: "Cut " + std::to_string( num ) + " brushes";
}

// the line, and the cut through all that is selected
void idEditorCut::AddLines( kitColor_t color, idEditorLines &lines ) const {
	constexpr float MARGIN = 8.0f;

	if ( !IsLine() ) {
		return;
	}
	lines.Line( from, to, color, 2.0f );

	const idPlane  plane = Plane();
	const idBounds around = bounds.Expand( MARGIN );
	idFixedWinding cut( plane.Normal(), plane.Dist() );
	for ( int i = 0; i < 6; i++ ) {
		idVec3 inwards = vec3_origin;
		inwards[i / 2] = i % 2 ? -1.0f : 1.0f;

		idPlane side( inwards, 0.0f );
		side.FitThroughPoint( around[i % 2] );
		if ( !cut.ClipInPlace( side ) ) {
			return;
		}
	}
	for ( int i = 0; i < cut.GetNumPoints(); i++ ) {
		lines.Line( cut[i].ToVec3(),
			cut[( i + 1 ) % cut.GetNumPoints()].ToVec3(),
			color.WithAlpha( 150 ) );
	}
}
