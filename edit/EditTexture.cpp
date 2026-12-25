// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <limits>
#include <numbers>

#include "precompiled.h"

#include "EditTexture.h"

/*
==============================================================================

    Pairs of numbers

==============================================================================
*/

static double Dot( const editPair_t &a, const editPair_t &b ) {
	return a[0] * b[0] + a[1] * b[1];
}

static double Determinant( const std::array<editPair_t, 2> &rows ) {
	return rows[0][0] * rows[1][1] - rows[0][1] * rows[1][0];
}

// The columns of the inverse. Of two ways on the surface they are what the
// numbers of a place are made with, and the other way round
static std::array<editPair_t, 2> InverseColumns(
	const std::array<editPair_t, 2> &rows ) {
	const double scale = 1.0 / Determinant( rows );
	return { { { rows[1][1] * scale, -rows[1][0] * scale },
		{ -rows[0][1] * scale, rows[0][0] * scale } } };
}

editPair_t editTextureChange_t::operator()( const editPair_t &st ) const {
	return { Dot( rows[0], st ) + shift[0], Dot( rows[1], st ) + shift[1] };
}

/*
================
SetMatrix

Without what is left of a right angle, or of a way there and back. A millionth
of an image is less than a texel of it
================
*/
static void SetMatrix( editSide_t &side, const std::array<editPair_t, 2> &rows,
	const editPair_t &shift ) {
	const auto round = []( double number, double steps ) {
		return static_cast<float>( std::round( number * steps ) / steps + 0.0 );
	};

	for ( int i = 0; i < 2; i++ ) {
		side.texture[i].Set( round( rows[i][0], 1e10 ),
			round( rows[i][1], 1e10 ), round( shift[i], 1e6 ) );
	}
}

/*
==============================================================================

    The matrix of a side

    Its rows belong to two axes that the engine finds from the normal.

==============================================================================
*/

class idSideAxes {
public:
	explicit idSideAxes( const idPlane &plane ) {
		idVec3 right, down;
		idMapBrushSide::ComputeAxisBase( plane.Normal(), right, down );
		axes = { EditVector( right ), EditVector( down ) };
	}

	editPair_t operator()( const editVector_t &point ) const {
		return { EditVector_Dot( axes[0], point ),
			EditVector_Dot( axes[1], point ) };
	}
	editVector_t operator()( const idVec3 &row ) const {
		return EditVector_Add( EditVector_Multiply( axes[0], row[0] ),
			EditVector_Multiply( axes[1], row[1] ) );
	}

private:
	std::array<editVector_t, 2> axes;
};

static std::array<editPair_t, 2> RowsOf( const editSide_t &side ) {
	return { { { side.texture[0][0], side.texture[0][1] },
		{ side.texture[1][0], side.texture[1][1] } } };
}

static editPair_t ShiftOf( const editSide_t &side ) {
	return { side.texture[0][2], side.texture[1][2] };
}

bool EditTexture_IsFlat( const editSide_t &side ) {
	return std::fabs( Determinant( RowsOf( side ) ) ) < 1e-12;
}

/*
==============================================================================

    idEditTexture

==============================================================================
*/

idEditTexture::idEditTexture( const editSide_t &side,
	const idFixedWinding &winding, const idVec3 &origin,
	const editTextureSize_t &size )
	: size( size ) {
	const std::array<editPair_t, 2> rows = RowsOf( side );
	start = ShiftOf( side );
	edges = InverseColumns( rows );

	const idSideAxes axes( side.plane );
	low.fill( std::numeric_limits<double>::max() );
	high.fill( std::numeric_limits<double>::lowest() );
	for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
		const editPair_t at =
			axes( EditVector( winding[i].ToVec3() + origin ) );
		AddNumbers(
			{ Dot( rows[0], at ) + start[0], Dot( rows[1], at ) + start[1] } );
	}
	if ( winding.GetNumPoints() == 0 ) {
		low = high = start;
	}
}

idEditTexture::idEditTexture(
	const editPatch_t &patch, const editTextureSize_t &size )
	: size( size ), edges( { { { size.width, 0.0 }, { 0.0, size.height } } } ) {
	low.fill( std::numeric_limits<double>::max() );
	high.fill( std::numeric_limits<double>::lowest() );
	for ( const editPoint_t &point : patch.points ) {
		AddNumbers( { point.st.x, point.st.y } );
	}
}

void idEditTexture::AddNumbers( const editPair_t &st ) {
	for ( int i = 0; i < 2; i++ ) {
		low[i] = std::min( low[i], st[i] );
		high[i] = std::max( high[i], st[i] );
	}
}

editPair_t idEditTexture::Middle() const {
	return { ( low[0] + high[0] ) * 0.5, ( low[1] + high[1] ) * 0.5 };
}

/*
================
idEditTexture::Layout
================
*/
editTextureLayout_t idEditTexture::Layout() const {
	const auto &[along, down] = edges;
	double width = std::hypot( along[0], along[1] );
	double radians = std::atan2( -along[1], along[0] );
	double height =
		down[0] * std::sin( radians ) + down[1] * std::cos( radians );

	// mirrored from left to right, and not from top to bottom and turned
	if ( height < 0.0 ) {
		width = -width;
		height = -height;
		radians += radians > 0.0 ? -std::numbers::pi : std::numbers::pi;
	}

	// how much of an image lies between its start and the point 0 0
	const auto part = []( double number ) {
		const double rest = number - std::floor( number );
		return rest > 1.0 - 1e-4 ? 0.0 : rest;
	};

	const auto round = []( double number ) {
		return std::round( number * 1e3 ) / 1e3 + 0.0; // -0 is 0
	};
	return {
		.scale = { round( width / size.width ), round( height / size.height ) },
		.degrees = round( radians * ( 180.0 / std::numbers::pi ) ),
		.shift = { round( part( -start[0] ) * std::fabs( width ) ),
			round( part( start[1] ) * height ) },
	};
}

editTextureChange_t idEditTexture::Move( const editPair_t &by ) const {
	const auto [toS, toT] = InverseColumns( edges );
	const editPair_t back = { -by[0], by[1] };

	return { .shift = { Dot( toS, back ), Dot( toT, back ) } };
}

editTextureChange_t idEditTexture::Slide( const editPair_t &by ) const {
	const auto [scale, degrees, shift] = Layout();

	return { .shift = { -by[0] / ( std::fabs( scale[0] ) * size.width ),
				 by[1] / ( scale[1] * size.height ) } };
}

/*
================
idEditTexture::Exchange

From numbers to the place on the surface, by the old edges, and back by the new
ones
================
*/
editTextureChange_t idEditTexture::Exchange(
	const std::array<editPair_t, 2> &newEdges ) const {
	const auto [toS, toT] = InverseColumns( newEdges );

	editTextureChange_t change;
	for ( int i = 0; i < 2; i++ ) {
		change.rows[0][i] = Dot( toS, edges[i] );
		change.rows[1][i] = Dot( toT, edges[i] );
	}

	const editPair_t middle = Middle();
	const editPair_t moved = change( middle );
	change.shift = { middle[0] - moved[0], middle[1] - moved[1] };
	return change;
}

editTextureChange_t idEditTexture::Rotate( double degrees ) const {
	const double radians = degrees * ( std::numbers::pi / 180.0 );
	const double s = std::sin( radians );
	const double c = std::cos( radians );

	const auto turn = [&]( const editPair_t &edge ) {
		return editPair_t{ c * edge[0] + s * edge[1],
			c * edge[1] - s * edge[0] };
	};
	return Exchange( { turn( edges[0] ), turn( edges[1] ) } );
}

editTextureChange_t idEditTexture::Scale( const editPair_t &factors ) const {
	std::array<editPair_t, 2> scaled = edges;
	for ( int i = 0; i < 2; i++ ) {
		scaled[i] = { edges[i][0] * factors[i], edges[i][1] * factors[i] };
	}
	return Exchange( scaled );
}

editTextureChange_t idEditTexture::Fit( const editPair_t &times ) const {
	editTextureChange_t change;
	for ( int i = 0; i < 2; i++ ) {
		const double length = high[i] - low[i];
		if ( length > 0.0 ) {
			change.rows[i][i] = times[i] / length;
			change.shift[i] = -low[i] * change.rows[i][i];
		}
	}
	return change;
}

editTextureChange_t idEditTexture::Lay(
	const editTextureLayout_t &layout ) const {
	const double radians = layout.degrees * ( std::numbers::pi / 180.0 );
	const double s = std::sin( radians );
	const double c = std::cos( radians );
	const double width = layout.scale[0] * size.width;
	const double height = layout.scale[1] * size.height;

	return Exchange(
		{ { { c * width, -s * width }, { s * height, c * height } } } );
}

/*
==============================================================================

    Changes

==============================================================================
*/

void EditTexture_Apply( editSide_t &side, const editTextureChange_t &change ) {
	const std::array<editPair_t, 2> old = RowsOf( side );

	std::array<editPair_t, 2> rows;
	for ( int i = 0; i < 2; i++ ) {
		for ( int j = 0; j < 2; j++ ) {
			rows[i][j] =
				change.rows[i][0] * old[0][j] + change.rows[i][1] * old[1][j];
		}
	}
	SetMatrix( side, rows, change( ShiftOf( side ) ) );
}

void EditTexture_Apply(
	editPatch_t &patch, const editTextureChange_t &change ) {
	for ( editPoint_t &point : patch.points ) {
		const editPair_t st = change( { point.st.x, point.st.y } );
		point.st =
			idVec2( static_cast<float>( st[0] ), static_cast<float>( st[1] ) );
	}
}

/*
==============================================================================

    Over an edge

==============================================================================
*/

editTextureSource_t EditTexture_Source(
	const editSide_t &side, const idVec3 &origin, const idVec3 &middle ) {
	return {
		.plane = side.plane.Translate( origin ),
		.texture = { side.texture[0], side.texture[1] },
		.material = side.material,
		.middle = middle + origin,
	};
}

/*
================
SetProjection

The texture that has some numbers at a point, and changes along the side by
two directions
================
*/
static void SetProjection( editSide_t &side, const idVec3 &origin,
	const std::array<editVector_t, 2> &directions, const editVector_t &point,
	const editPair_t &numbers ) {
	const idSideAxes axes( side.plane );

	// what is a little beside the plane counts as on it
	const editVector_t normal = EditVector( side.plane.Normal() );
	const double       distance =
		EditVector_Dot( normal, point ) - side.plane.Translate( origin ).Dist();
	const editPair_t at = axes(
		EditVector_Add( point, EditVector_Multiply( normal, -distance ) ) );

	const std::array<editPair_t, 2> rows = { axes( directions[0] ),
		axes( directions[1] ) };
	SetMatrix( side, rows,
		{ numbers[0] - Dot( rows[0], at ), numbers[1] - Dot( rows[1], at ) } );
}

// how the numbers of a source change along each axis of the world
static std::array<editVector_t, 2> Directions(
	const editTextureSource_t &source ) {
	const idSideAxes axes( source.plane );
	return { axes( source.texture[0] ), axes( source.texture[1] ) };
}

static editPair_t NumbersAt(
	const editTextureSource_t &source, const editVector_t &point ) {
	const auto [s, t] = Directions( source );
	return { EditVector_Dot( s, point ) + source.texture[0][2],
		EditVector_Dot( t, point ) + source.texture[1][2] };
}

/*
================
EditTexture_Continue

Turn the texture around the line where the planes meet, by the angle between
them
================
*/
void EditTexture_Continue( editSide_t &side, const idVec3 &origin,
	const editTextureSource_t &source ) {
	const idPlane      plane = side.plane.Translate( origin );
	const editVector_t from = EditVector( source.plane.Normal() );
	const editVector_t to = EditVector( plane.Normal() );
	const editVector_t line = EditVector_Cross( from, to );
	const double       squared = EditVector_Dot( line, line );

	side.material = source.material;

	std::array<editVector_t, 2> directions = Directions( source );
	if ( squared < 1e-6 ) {
		const editVector_t point = EditVector_Multiply( to, plane.Dist() );
		SetProjection(
			side, origin, directions, point, NumbersAt( source, point ) );
		return;
	}

	// the point of the line that is next to the origin
	const editVector_t point = EditVector_Multiply(
		EditVector_Add( EditVector_Multiply(
							EditVector_Cross( to, line ), source.plane.Dist() ),
			EditVector_Multiply(
				EditVector_Cross( line, from ), plane.Dist() ) ),
		1.0 / squared );

	const double degrees =
		std::atan2( std::sqrt( squared ), EditVector_Dot( from, to ) )
		* ( 180.0 / std::numbers::pi );
	const idEditTransform turn = idEditTransform::Rotate(
		idVec3( static_cast<float>( line[0] ), static_cast<float>( line[1] ),
			static_cast<float>( line[2] ) ),
		degrees, vec3_origin );
	for ( editVector_t &direction : directions ) {
		direction = turn.Direction( direction );
	}
	SetProjection(
		side, origin, directions, point, NumbersAt( source, point ) );
}

/*
==============================================================================

    From a side onto a patch

==============================================================================
*/

/*
================
idPatchSheet

A patch as one looks at it from one of its four edges: points along the edge,
and steps away from it
================
*/
class idPatchSheet {
public:
	idPatchSheet( editPatch_t &patch, int edge )
		: patch( patch ), edge( edge ) {}

	static constexpr int NUM_EDGES = 4;

	int Length() const { return IsColumn() ? patch.height : patch.width; }
	int Steps() const { return IsColumn() ? patch.width : patch.height; }

	editPoint_t &At( int along, int step ) const {
		const int far = ( edge & 1 ) != 0 ? Steps() - 1 - step : step;
		const int column = IsColumn() ? far : along;
		const int row = IsColumn() ? along : far;
		return patch.points[column * patch.height + row];
	}

	idVec3 Middle() const {
		idVec3 sum = vec3_origin;
		for ( int i = 0; i < Length(); i++ ) {
			sum += At( i, 0 ).xyz;
		}
		return sum / static_cast<float>( Length() );
	}

	// the way to the next points. The longest counts, as in
	// EditPatch_SetNaturalTexture
	float StepLength( int step ) const {
		float longest = 0.0f;
		for ( int i = 0; i < Length(); i++ ) {
			longest = std::max( longest,
				( At( i, step + 1 ).xyz - At( i, step ).xyz ).Length() );
		}
		return longest;
	}

private:
	editPatch_t &patch;
	int          edge;

	bool IsColumn() const { return edge < 2; }
};

static bool IsOn( const idPlane &plane, const idVec3 &point ) {
	constexpr float EPSILON = 0.5f;
	return idMath::Fabs( plane.Distance( point ) ) < EPSILON;
}

/*
================
FindSharedEdge

The edge of a patch that lies on the side. Of two, as an arch has them, the one
that is nearer. Nothing if the whole patch lies there
================
*/
static std::optional<idPatchSheet> FindSharedEdge( editPatch_t &patch,
	const idVec3 &origin, const editTextureSource_t &source ) {
	std::optional<idPatchSheet> nearest;
	float                       nearestDistance = 0.0f;

	if ( std::ranges::all_of( patch.points, [&]( const editPoint_t &point ) {
			 return IsOn( source.plane, point.xyz + origin );
		 } ) ) {
		return std::nullopt;
	}

	for ( int edge = 0; edge < idPatchSheet::NUM_EDGES; edge++ ) {
		const idPatchSheet sheet( patch, edge );

		bool isOn = true;
		for ( int i = 0; i < sheet.Length(); i++ ) {
			isOn &= IsOn( source.plane, sheet.At( i, 0 ).xyz + origin );
		}
		const float distance =
			( sheet.Middle() + origin - source.middle ).Length();
		if ( isOn && ( !nearest || distance < nearestDistance ) ) {
			nearest.emplace( sheet );
			nearestDistance = distance;
		}
	}
	return nearest;
}

void EditTexture_Continue( editPatch_t &patch, const idVec3 &origin,
	const editTextureSource_t &source ) {
	const std::array<editVector_t, 2> directions = Directions( source );
	const auto                        setNumbers = [&]( editPoint_t &point ) {
        const editPair_t numbers =
            NumbersAt( source, EditVector( point.xyz + origin ) );
        point.st = idVec2( static_cast<float>( numbers[0] ),
								   static_cast<float>( numbers[1] ) );
	};

	patch.material = source.material;

	const std::optional<idPatchSheet> sheet =
		FindSharedEdge( patch, origin, source );
	if ( !sheet ) {
		std::ranges::for_each( patch.points, setNumbers );
		return;
	}

	const idVec3 middle = sheet->Middle();
	for ( int i = 0; i < sheet->Length(); i++ ) {
		setNumbers( sheet->At( i, 0 ) );

		// on the side, across the edge and away from the side
		const int    last = sheet->Length() - 1;
		const idVec3 along = sheet->At( std::min( i + 1, last ), 0 ).xyz
			- sheet->At( std::max( i - 1, 0 ), 0 ).xyz;
		idVec3 across = source.plane.Normal().Cross( along );
		across.Normalize();

		// a patch that begins flat on the side says where it goes itself
		const idVec3 step = sheet->At( i, 1 ).xyz - sheet->At( i, 0 ).xyz;
		const float  forward = across * step;
		const bool   isFlat = idMath::Fabs( forward ) > 0.3f * step.Length();
		const float  side =
            isFlat ? forward : across * ( middle + origin - source.middle );
		if ( side < 0.0f ) {
			across = -across;
		}

		const editVector_t way = EditVector( across );
		const idVec2       each(
            static_cast<float>( EditVector_Dot( directions[0], way ) ),
            static_cast<float>( EditVector_Dot( directions[1], way ) ) );
		for ( int j = 1; j < sheet->Steps(); j++ ) {
			sheet->At( i, j ).st =
				sheet->At( i, j - 1 ).st + each * sheet->StepLength( j - 1 );
		}
	}
}
