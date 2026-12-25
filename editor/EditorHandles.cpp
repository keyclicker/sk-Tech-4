// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditorHandles.h"
#include "EditorPicking.h"

static constexpr kitColor_t AXIS_COLORS[3] = { { 226, 80, 84, 255 },
	{ 116, 186, 72, 255 }, { 76, 132, 240, 255 } };
static constexpr kitColor_t HOT_COLOR = { 255, 214, 90, 255 };

// what it does, for the history
const char *EditorTool_Name( editorTool_t tool ) {
	static constexpr const char *NAMES[] = { "Move", "Rotate", "Size", "Brush",
		"Move", "Move", "Cut" };
	static_assert(
		std::size( NAMES ) == static_cast<size_t>( editorTool_t::COUNT ) );
	return NAMES[static_cast<int>( tool )];
}

float EditorSnap_Round( float value, float grid ) {
	return grid > 0.0f ? floorf( value / grid + 0.5f ) * grid : value;
}

static idVec3 Between( const idVec3 &from, const idVec3 &to, float part ) {
	return from + ( to - from ) * part;
}

static idVec3 AxisVector( int axis ) {
	idVec3 vector = vec3_origin;
	vector[axis] = 1.0f;
	return vector;
}

/*
==============================================================================

    idEditorHandles

==============================================================================
*/

idEditorHandles::idEditorHandles( editorTool_t tool,
	const idEditorCamera &camera, const idBounds &bounds, const idVec3 &pivot,
	float scale )
	: camera( camera ), bounds( bounds ), center( pivot ), scale( scale ) {
	constexpr float LENGTH = 84.0f; // of an arrow, in the interface

	size = LENGTH * scale * camera.UnitsPerPixel( center );

	for ( int axis = 0; axis < 3; axis++ ) {
		const bool isAlong = IsAlongView( axis );

		if ( tool == editorTool_t::MOVE ) {
			if ( !isAlong ) {
				grips.push_back( { editorGrip_t::LINE, axis } );
			}
			if ( isAlong || !camera.IsFlat() ) {
				grips.push_back( { editorGrip_t::PLANE, axis } );
			}
		} else if ( tool == editorTool_t::ROTATE ) {
			if ( isAlong || !camera.IsFlat() ) {
				grips.push_back( { editorGrip_t::RING, axis } );
			}
		} else if ( tool == editorTool_t::SCALE ) {
			const bool isThin = bounds[1][axis] - bounds[0][axis] < 0.01f;
			if ( !isThin && !( isAlong && camera.IsFlat() ) ) {
				grips.push_back( { editorGrip_t::FACE, axis, 1 } );
				grips.push_back( { editorGrip_t::FACE, axis, -1 } );
			}
		}
	}
}

// then there is nothing to see of it
bool idEditorHandles::IsAlongView( int axis ) const {
	idVec3 view = camera.Axis()[0];
	if ( !camera.IsFlat() ) {
		view = center - camera.Origin();
		view.Normalize();
	}
	return idMath::Fabs( view[axis] ) > 0.98f;
}

idVec3 idEditorHandles::FaceCenter( const editorGrip_t &grip ) const {
	idVec3 point = bounds.GetCenter();
	point[grip.axis] = bounds[grip.side > 0][grip.axis];
	return point;
}

std::array<idVec3, 4> idEditorHandles::PlaneCorners( int axis ) const {
	constexpr float NEAR_SIDE = 0.2f;
	constexpr float FAR_SIDE = 0.42f;

	const idVec3 a = AxisVector( ( axis + 1 ) % 3 ) * size;
	const idVec3 b = AxisVector( ( axis + 2 ) % 3 ) * size;
	return { center + a * NEAR_SIDE + b * NEAR_SIDE,
		center + a * FAR_SIDE + b * NEAR_SIDE,
		center + a * FAR_SIDE + b * FAR_SIDE,
		center + a * NEAR_SIDE + b * FAR_SIDE };
}

std::vector<idVec3> idEditorHandles::RingPoints( int axis ) const {
	constexpr int NUM = 48;

	std::vector<idVec3> points;
	for ( int i = 0; i <= NUM; i++ ) {
		const float angle = idMath::TWO_PI * i / NUM;
		points.push_back( center
			+ AxisVector( ( axis + 1 ) % 3 ) * ( idMath::Cos( angle ) * size )
			+ AxisVector( ( axis + 2 ) % 3 )
				* ( idMath::Sin( angle ) * size ) );
	}
	return points;
}

/*
================
idEditorHandles::PixelsTo

Nothing if it is out of reach
================
*/
std::optional<float> idEditorHandles::PixelsTo(
	const editorGrip_t &grip, kitVec_t pixel ) const {
	const float reach = 7.0f * scale;

	float      nearest = idMath::INFINITY;
	const auto addLine = [&]( const idVec3 &from, const idVec3 &to ) {
		nearest = std::min( nearest,
			EditorPicking_LineDistance( camera, from, to, pixel )
				.value_or( nearest ) );
	};

	switch ( grip.type ) {
		case editorGrip_t::LINE: {
			addLine( center + AxisVector( grip.axis ) * ( size * 0.15f ),
				center + AxisVector( grip.axis ) * size );
			break;
		}
		case editorGrip_t::PLANE: {
			const std::array<idVec3, 4> corners = PlaneCorners( grip.axis );
			for ( size_t i = 0; i < corners.size(); i++ ) {
				addLine( corners[i], corners[( i + 1 ) % 4] );
			}
			// all of the square, a line across is as good as its area
			for ( const float part : { 0.25f, 0.5f, 0.75f } ) {
				addLine( Between( corners[0], corners[1], part ),
					Between( corners[3], corners[2], part ) );
			}
			break;
		}
		case editorGrip_t::RING: {
			const std::vector<idVec3> points = RingPoints( grip.axis );
			for ( size_t i = 1; i < points.size(); i++ ) {
				addLine( points[i - 1], points[i] );
			}
			break;
		}
		case editorGrip_t::FACE: {
			const idVec3 point = FaceCenter( grip );
			addLine( point, point );
			break;
		}
		case editorGrip_t::STRETCH:
		case editorGrip_t::WHOLE:
		case editorGrip_t::NORMAL: break;
	}
	return nearest <= reach ? std::optional( nearest ) : std::nullopt;
}

std::optional<editorGrip_t> idEditorHandles::Hit( kitVec_t pixel ) const {
	std::optional<editorGrip_t> hit;
	float                       nearest = idMath::INFINITY;

	for ( const editorGrip_t &grip : grips ) {
		if ( const auto distance = PixelsTo( grip, pixel );
			distance && *distance < nearest ) {
			nearest = *distance;
			hit = grip;
		}
	}
	return hit;
}

void idEditorHandles::AddLines(
	idEditorLines &lines, const std::optional<editorGrip_t> &hot ) const {
	const float width = 2.5f * scale;

	for ( const editorGrip_t &grip : grips ) {
		const kitColor_t color =
			hot == grip ? HOT_COLOR : AXIS_COLORS[grip.axis];
		const idVec3 out = AxisVector( grip.axis );

		switch ( grip.type ) {
			case editorGrip_t::LINE:
				lines.Line( center + out * ( size * 0.15f ),
					center + out * ( size * 0.85f ), color, width );
				lines.Cone( center + out * size, center + out * ( size * 0.8f ),
					size * 0.06f, color );
				break;
			case editorGrip_t::PLANE: {
				const std::array<idVec3, 4> c = PlaneCorners( grip.axis );
				const kitColor_t            inside = color.WithAlpha( 90 );
				lines.Triangle( c[0], c[1], c[2], inside );
				lines.Triangle( c[0], c[2], c[3], inside );
				for ( size_t i = 0; i < c.size(); i++ ) {
					lines.Line( c[i], c[( i + 1 ) % 4], color, 1.5f * scale );
				}
				break;
			}
			case editorGrip_t::RING: {
				const std::vector<idVec3> points = RingPoints( grip.axis );
				for ( size_t i = 1; i < points.size(); i++ ) {
					lines.Line( points[i - 1], points[i], color, width );
				}
				break;
			}
			case editorGrip_t::FACE: {
				const idVec3 point = FaceCenter( grip );
				lines.Cube( point, mat3_identity,
					4.5f * scale * camera.UnitsPerPixel( point ), color );
				break;
			}
			case editorGrip_t::STRETCH:
			case editorGrip_t::WHOLE:
			case editorGrip_t::NORMAL: break;
		}
	}
}

/*
==============================================================================

    idEditorDrag

==============================================================================
*/

idEditorDrag::idEditorDrag( editorGrip_t grip, kitVec_t start,
	const idBounds &bounds, const idVec3 &anchor, const idVec3 &reference )
	: grip( grip ),
	  start( start ),
	  bounds( bounds ),
	  anchor( anchor ),
	  reference( reference ),
	  last( start ) {
	motion.about =
		grip.type == editorGrip_t::RING ? anchor : bounds.GetCenter();
}

editorMotion_t idEditorDrag::To(
	const idEditorCamera &camera, kitVec_t pixel, const editorSnap_t &snap ) {
	const bool isMove = grip.type == editorGrip_t::LINE
		|| grip.type == editorGrip_t::PLANE
		|| grip.type == editorGrip_t::NORMAL;

	if ( isMove ) {
		MoveTo( camera, pixel, snap.grid );
	} else if ( grip.type == editorGrip_t::RING ) {
		TurnTo( camera, pixel, snap.degrees );
	} else {
		ScaleTo( camera, pixel, snap.grid );
	}
	return motion;
}

/*
================
idEditorDrag::Slide

How far the anchor goes along the axis or in the plane. As far as the last
time if the mouse is where no point of them is, above the horizon for one
================
*/
idVec3 idEditorDrag::Slide(
	const idEditorCamera &camera, kitVec_t pixel ) const {
	constexpr float FARTHEST = 16384.0f;

	const editorRay_t from = camera.RayAt( start );
	const editorRay_t to = camera.RayAt( pixel );
	idVec3            by = motion.by;

	if ( grip.type == editorGrip_t::PLANE ) {
		idPlane plane( AxisVector( grip.axis ), 0.0f );
		plane.FitThroughPoint( anchor );

		const auto first = from.Hit( plane );
		const auto now = to.Hit( plane );
		if ( first && now ) {
			by = to.At( *now ) - from.At( *first );
			by[grip.axis] = 0.0f;
		}
	} else {
		const idVec3 axis = grip.type == editorGrip_t::NORMAL
			? grip.direction
			: AxisVector( grip.axis );
		const auto   first = from.NearestOn( anchor, axis );
		const auto   now = to.NearestOn( anchor, axis );
		if ( first && now ) {
			by = axis * ( *now - *first );
		}
	}
	return by.Length() <= FARTHEST ? by : motion.by;
}

/*
================
idEditorDrag::MoveTo

An axis that moves by less than half of the grid doesn't at all, so something
that isn't on the grid can be moved along one side only. A slope has no lines of
the grid to go to, it moves by the size of it
================
*/
void idEditorDrag::MoveTo(
	const idEditorCamera &camera, kitVec_t pixel, float grid ) {
	motion.by = Slide( camera, pixel );

	const bool isSlope = grip.type == editorGrip_t::NORMAL
		&& std::ranges::none_of( std::array{ 0, 1, 2 }, [&]( int axis ) {
			   return idMath::Fabs( grip.direction[axis] ) > 0.9999f;
		   } );
	if ( isSlope ) {
		motion.by = grip.direction
			* EditorSnap_Round( motion.by * grip.direction, grid );
		return;
	}
	for ( int i = 0; i < 3 && grid > 0.0f; i++ ) {
		motion.by[i] = idMath::Fabs( motion.by[i] ) < grid * 0.5f
			? 0.0f
			: EditorSnap_Round( reference[i] + motion.by[i], grid )
				- reference[i];
	}
}

/*
================
idEditorDrag::TurnTo

By the way of the mouse around the middle on the screen, which works from any
side, and more than once around
================
*/
void idEditorDrag::TurnTo(
	const idEditorCamera &camera, kitVec_t pixel, float step ) {
	const auto center = camera.Project( motion.about );
	if ( !center ) {
		return;
	}
	const auto angle = [&]( kitVec_t point ) {
		return RAD2DEG( atan2f( center->y - point.y, point.x - center->x ) );
	};
	turned += idMath::AngleNormalize180( angle( pixel ) - angle( last ) );
	last = pixel;

	// seen from behind it is the other way around
	const idVec3 view =
		camera.IsFlat() ? camera.Axis()[0] : motion.about - camera.Origin();
	const float degrees = view[grip.axis] > 0.0f ? -turned : turned;
	motion.degrees = EditorSnap_Round( degrees, step );
}

// move a side of the bounds, by a factor for its axis
void idEditorDrag::SetFace( float distance, float grid ) {
	const int   axis = grip.axis;
	const float face = bounds[grip.side > 0][axis];
	const float fixed = bounds[grip.side <= 0][axis];
	const float smallest = grid > 0.0f ? grid : 1.0f;

	const float moved =
		distance == 0.0f ? face : EditorSnap_Round( face + distance, grid );
	const float size = std::max( smallest, ( moved - fixed ) * grip.side );

	motion.factors[axis] = size / ( ( face - fixed ) * grip.side );
	motion.about[axis] = fixed;
}

void idEditorDrag::ScaleTo(
	const idEditorCamera &camera, kitVec_t pixel, float grid ) {
	constexpr float SMALLEST = 0.01f;

	if ( grip.type == editorGrip_t::FACE ) {
		const idVec3 axis = AxisVector( grip.axis );
		const auto   first = camera.RayAt( start ).NearestOn( anchor, axis );
		const auto   now = camera.RayAt( pixel ).NearestOn( anchor, axis );
		if ( first && now ) {
			SetFace( *now - *first, grid );
		}
		return;
	}

	const auto center = camera.Project( motion.about );
	if ( !center ) {
		return;
	}
	const float before = std::max( 1.0f, ( start - *center ).Length() );
	float factor = std::max( SMALLEST, ( pixel - *center ).Length() / before );

	// the size that it is judged by is a multiple of the grid
	const idVec3 size = bounds[1] - bounds[0];
	const int    longest = size.x >= size.y && size.x >= size.z ? 0
		   : size.y >= size.z                                   ? 1
																: 2;
	const int judged = grip.type == editorGrip_t::STRETCH ? grip.axis : longest;
	if ( grid > 0.0f && size[judged] > SMALLEST ) {
		factor =
			std::max( grid, EditorSnap_Round( size[judged] * factor, grid ) )
			/ size[judged];
	}
	motion.factors = idVec3( 1.0f, 1.0f, 1.0f );
	if ( grip.type == editorGrip_t::STRETCH ) {
		motion.factors[grip.axis] = factor;
	} else {
		motion.factors *= factor;
	}
}

editorMotion_t idEditorDrag::ToNumber( float number ) const {
	editorMotion_t typed;
	typed.about = grip.type == editorGrip_t::RING ? anchor : bounds.GetCenter();

	switch ( grip.type ) {
		case editorGrip_t::LINE: typed.by[grip.axis] = number; break;
		// the first axis of the plane
		case editorGrip_t::PLANE: typed.by[grip.axis == 0] = number; break;
		case editorGrip_t::RING: typed.degrees = number; break;
		case editorGrip_t::STRETCH: typed.factors[grip.axis] = number; break;
		case editorGrip_t::FACE:
			typed.factors[grip.axis] =
				number / ( bounds[1][grip.axis] - bounds[0][grip.axis] );
			typed.about[grip.axis] = bounds[grip.side <= 0][grip.axis];
			break;
		case editorGrip_t::WHOLE: typed.factors *= number; break;
		case editorGrip_t::NORMAL: typed.by = grip.direction * number; break;
	}
	return typed;
}
