// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <limits>

#include "precompiled.h"

#include "EditPatchShape.h"
#include "EditTexture.h"

/*
==============================================================================

    Shapes in a box

==============================================================================
*/

// on the box: 1 and -1 are its sides, 0 is the middle between them
struct editBoxPlace_t {
	int right;
	int up;
};

/*
================
OutlineOf

The way across the tube, counterclockwise with the axis pointing at you: then
it is seen from outside
================
*/
static std::vector<editBoxPlace_t> OutlineOf( editPatchShape_t shape ) {
	switch ( shape ) {
		case editPatchShape_t::FLAT: break;
		case editPatchShape_t::BEVEL: return { { 1, -1 }, { 1, 1 }, { -1, 1 } };
		case editPatchShape_t::ENDCAP:
			return { { -1, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { -1, 1 } };
		case editPatchShape_t::CYLINDER:
			return { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 },
				{ -1, -1 }, { 0, -1 }, { 1, -1 }, { 1, 0 } };
	}
	return { { -1, 0 }, { 0, 0 }, { 1, 0 } };
}

editPatch_t EditPatch_InBox( const editPatchBox_t &box,
	const std::string &material, const editTextureSize_t &size ) {
	const std::vector<editBoxPlace_t> outline = OutlineOf( box.shape );
	const bool isFlat = box.shape == editPatchShape_t::FLAT;
	const int  right = ( box.axis + 1 ) % 3;
	const int  up = ( box.axis + 2 ) % 3;

	editPatch_t patch = { .material = material,
		.width = static_cast<int>( outline.size() ),
		.height = 3 };

	// from -1 and 1 to the sides of the box
	const auto within = [&]( int axis, int side ) {
		const float low = box.bounds[0][axis];
		const float high = box.bounds[1][axis];
		return side == 0 ? ( low + high ) * 0.5f : side < 0 ? low : high;
	};

	for ( const editBoxPlace_t across : outline ) {
		for ( int row = 0; row < patch.height; row++ ) {
			const int along = row - 1;

			// the rows of a flat one go across the axis and not along it
			editBoxPlace_t place = across;
			if ( isFlat ) {
				place.up = along;
			}
			for ( int i = 0; i < box.quarters % 4; i++ ) {
				place = { -place.up, place.right };
			}

			idVec3 xyz;
			xyz[right] = within( right, place.right );
			xyz[up] = within( up, place.up );
			xyz[box.axis] = within( box.axis, isFlat ? -1 : along );
			patch.points.push_back( { xyz, idVec2( 0.0f, 0.0f ) } );
		}
	}

	if ( box.isInside ) {
		EditPatch_Flip( patch );
	}
	EditPatch_SetNaturalTexture( patch, size );
	return patch;
}

void EditPatch_Flip( editPatch_t &patch ) {
	for ( int i = 0; i < patch.width / 2; i++ ) {
		std::swap_ranges( patch.points.begin() + i * patch.height,
			patch.points.begin() + ( i + 1 ) * patch.height,
			patch.points.end() - ( i + 1 ) * patch.height );
	}
}

// Rows become columns. This is seen from the other side
static void Transpose( editPatch_t &patch ) {
	std::vector<editPoint_t> turned;

	for ( int row = 0; row < patch.height; row++ ) {
		for ( int column = 0; column < patch.width; column++ ) {
			turned.push_back( patch.points[column * patch.height + row] );
		}
	}
	patch.points = std::move( turned );
	std::swap( patch.width, patch.height );
	std::swap( patch.horzSubdivisions, patch.vertSubdivisions );
}

/*
==============================================================================

    Caps

==============================================================================
*/

// nearer than that is the same place
static constexpr float SAME_PLACE = 0.01f;

static bool IsStraight(
	const idVec3 &from, const idVec3 &middle, const idVec3 &to ) {
	const idVec3 across = ( middle - from ).Cross( to - from );
	return across.Length() <= SAME_PLACE * ( to - from ).Length()
		&& ( middle - from ) * ( to - middle ) >= 0.0f;
}

static bool IsStraight( const std::vector<idVec3> &curve ) {
	for ( size_t i = 0; i + 2 < curve.size(); i++ ) {
		if ( !IsStraight( curve[i], curve[i + 1], curve[i + 2] ) ) {
			return false;
		}
	}
	return true;
}

static std::vector<idVec3> CurveAt( const editPatch_t &patch, int row ) {
	std::vector<idVec3> curve;
	curve.reserve( patch.width );
	for ( int i = 0; i < patch.width; i++ ) {
		curve.push_back( patch.points[i * patch.height + row].xyz );
	}
	return curve;
}

/*
================
CenterOf

What all of the filled curve is next to: the corner behind a quarter, the
middle between the legs or of the circle
================
*/
static idVec3 CenterOf( const std::vector<idVec3> &curve ) {
	if ( curve.size() == 3 ) {
		return curve[0] + curve[2] - curve[1];
	}
	if ( !curve.front().Compare( curve.back(), SAME_PLACE ) ) {
		return ( curve.front() + curve.back() ) * 0.5f;
	}

	idVec3 sum = vec3_origin;
	int    count = 0;
	for ( size_t i = 0; i + 1 < curve.size(); i += 2 ) {
		sum += curve[i];
		count++;
	}
	return sum / static_cast<float>( count );
}

/*
================
FillCurve

From the curve to a point, seen from outside
================
*/
static editPatch_t FillCurve( const std::vector<idVec3> &curve,
	const idVec3 &center, const idVec3 &outside ) {
	editPatch_t cap = { .width = static_cast<int>( curve.size() ),
		.height = 3 };

	idVec3 normal = vec3_origin;
	for ( size_t i = 0; i < curve.size(); i++ ) {
		for ( const idVec3 &point :
			{ curve[i], ( curve[i] + center ) * 0.5f, center } ) {
			cap.points.push_back( { point, idVec2( 0.0f, 0.0f ) } );
		}
		// every second point is on the curve
		if ( i >= 2 && i % 2 == 0 ) {
			normal += ( curve[i] - curve[i - 2] ).Cross( center - curve[i] );
		}
	}
	if ( normal * outside < 0.0f ) {
		EditPatch_Flip( cap );
	}
	return cap;
}

std::vector<editPatch_t> EditPatch_Caps( const editPatch_t &patch,
	bool isCorner, const idVec3 &origin, const std::string &material,
	const editTextureSize_t &size ) {
	std::vector<editPatch_t> caps;

	// the tube can go along the rows or along the columns
	editPatch_t tube = patch;
	if ( IsStraight( CurveAt( tube, 0 ) ) ) {
		Transpose( tube );
	}

	for ( const int end : { 0, tube.height - 1 } ) {
		const std::vector<idVec3> curve = CurveAt( tube, end );
		if ( IsStraight( curve ) ) {
			continue;
		}

		idVec3 outside = vec3_origin;
		for ( int i = 0; i < tube.width; i++ ) {
			const int  before = end == 0 ? 1 : end - 1;
			const auto at = [&]( int row ) {
				return tube.points[i * tube.height + row].xyz;
			};
			outside += at( end ) - at( before );
		}
		if ( outside.Normalize() == 0.0f ) {
			continue;
		}

		std::vector<editPatch_t> parts;
		if ( !isCorner ) {
			parts.push_back( FillCurve( curve, CenterOf( curve ), outside ) );
		}
		for ( size_t i = 0; isCorner && i + 2 < curve.size(); i += 2 ) {
			const std::vector<idVec3> quarter(
				curve.begin() + i, curve.begin() + i + 3 );
			if ( !IsStraight( quarter ) ) {
				parts.push_back( FillCurve( quarter, quarter[1], outside ) );
			}
		}

		// flat, so the texture is that of a side of a brush
		const idPlane             plane( outside, outside * curve[0] );
		const editTextureSource_t look = EditTexture_Source(
			EditSide( plane, material, size ), origin, curve[0] );
		for ( editPatch_t &part : parts ) {
			EditTexture_Continue( part, origin, look );
			part.horzSubdivisions = tube.horzSubdivisions;
			part.vertSubdivisions = tube.horzSubdivisions > 0 ? 1 : 0;
			caps.push_back( std::move( part ) );
		}
	}
	return caps;
}

/*
==============================================================================

    Columns and rows

==============================================================================
*/

using editColumn_t = std::vector<editPoint_t>;

static editPoint_t Mix(
	const editPoint_t &a, const editPoint_t &b, float part ) {
	return { a.xyz + ( b.xyz - a.xyz ) * part, a.st + ( b.st - a.st ) * part };
}

static editColumn_t Mix(
	const editColumn_t &a, const editColumn_t &b, float part ) {
	editColumn_t mixed;
	for ( size_t i = 0; i < a.size(); i++ ) {
		mixed.push_back( Mix( a[i], b[i], part ) );
	}
	return mixed;
}

static float Distance( const editColumn_t &a, const editColumn_t &b ) {
	float farthest = 0.0f;
	for ( size_t i = 0; i < a.size(); i++ ) {
		farthest = std::max( farthest, ( a[i].xyz - b[i].xyz ).Length() );
	}
	return farthest;
}

/*
================
SplitLongest

De Casteljau, in the middle of three columns
================
*/
static void SplitLongest( std::vector<editColumn_t> &columns ) {
	size_t longest = 0;
	float  length = -1.0f;
	for ( size_t i = 0; i + 2 < columns.size(); i += 2 ) {
		const float here = Distance( columns[i], columns[i + 1] )
			+ Distance( columns[i + 1], columns[i + 2] );
		if ( here > length + SAME_PLACE ) {
			longest = i;
			length = here;
		}
	}

	const auto         at = columns.begin() + static_cast<int>( longest );
	const editColumn_t before = Mix( at[0], at[1], 0.5f );
	const editColumn_t after = Mix( at[1], at[2], 0.5f );
	at[1] = before;
	columns.insert( at + 2, { Mix( before, after, 0.5f ), after } );
}

/*
================
JoinFlattest

The other way: of five columns the third is where it was, and the ends. If they
came from three they are those again
================
*/
static void JoinFlattest( std::vector<editColumn_t> &columns ) {
	size_t       best = 0;
	float        bestError = std::numeric_limits<float>::max();
	editColumn_t middle;

	for ( size_t i = 0; i + 4 < columns.size(); i += 2 ) {
		const editColumn_t ends = Mix( columns[i], columns[i + 4], 0.5f );
		const editColumn_t pull = Mix( ends, columns[i + 2], 2.0f );

		const float error =
			std::max( Distance( Mix( columns[i], pull, 0.5f ), columns[i + 1] ),
				Distance( Mix( pull, columns[i + 4], 0.5f ), columns[i + 3] ) );
		if ( error < bestError ) {
			best = i;
			bestError = error;
			middle = pull;
		}
	}

	const auto at = columns.begin() + static_cast<int>( best );
	at[1] = middle;
	columns.erase( at + 2, at + 4 );
}

static void SetWidth( editPatch_t &patch, int width ) {
	std::vector<editColumn_t> columns;
	for ( int i = 0; i < patch.width; i++ ) {
		const auto first = patch.points.begin() + i * patch.height;
		columns.emplace_back( first, first + patch.height );
	}

	while ( static_cast<int>( columns.size() ) < width ) {
		SplitLongest( columns );
	}
	while ( static_cast<int>( columns.size() ) > width ) {
		JoinFlattest( columns );
	}

	patch.width = width;
	patch.points.clear();
	for ( const editColumn_t &column : columns ) {
		patch.points.insert( patch.points.end(), column.begin(), column.end() );
	}
}

void EditPatch_Resize( editPatch_t &patch, int width, int height ) {
	SetWidth( patch, width );
	Transpose( patch );
	SetWidth( patch, height );
	Transpose( patch );
}
