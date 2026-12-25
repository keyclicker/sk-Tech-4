/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include <numbers>
#include <span>

#include "precompiled.h"

#include "EditPrimitive.h"
#include "EditTransform.h"

editVector_t EditVector( const idVec3 &vector ) {
	return { vector.x, vector.y, vector.z };
}

double EditVector_Dot( const editVector_t &a, const editVector_t &b ) {
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

editVector_t EditVector_Add( const editVector_t &a, const editVector_t &b ) {
	return { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
}

editVector_t EditVector_Multiply( const editVector_t &vector, double factor ) {
	return { vector[0] * factor, vector[1] * factor, vector[2] * factor };
}

editVector_t EditVector_Cross( const editVector_t &a, const editVector_t &b ) {
	return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
		a[0] * b[1] - a[1] * b[0] };
}

/*
==============================================================================

    idEditTransform

==============================================================================
*/

idEditTransform idEditTransform::Move( const idVec3 &distance ) {
	idEditTransform move;
	move.offset = EditVector( distance );
	return move;
}

/*
================
About

Leave the point where it is
================
*/
static idEditTransform About(
	const idEditTransform &transform, const idVec3 &point ) {
	return idEditTransform::Move( -point )
		.Then( transform )
		.Then( idEditTransform::Move( point ) );
}

idEditTransform idEditTransform::Rotate(
	const idVec3 &axis, double degrees, const idVec3 &about ) {
	// no rounding for the angles that maps are full of
	static constexpr double quarterSine[] = { 0.0, 1.0, 0.0, -1.0 };

	const double quarters = degrees / 90.0;
	const bool   isRight = quarters == std::floor( quarters );
	const int    quarter = isRight
		   ? static_cast<int>( quarters - 4.0 * std::floor( quarters / 4.0 ) )
		   : 0;
	const double radians = degrees * ( std::numbers::pi / 180.0 );
	const double s = isRight ? quarterSine[quarter] : std::sin( radians );
	const double c =
		isRight ? quarterSine[( quarter + 1 ) % 4] : std::cos( radians );

	editVector_t n = EditVector( axis );
	const double length = std::sqrt( EditVector_Dot( n, n ) );
	n = EditVector_Multiply( n, length > 0.0 ? 1.0 / length : 0.0 );

	// Rodrigues
	idEditTransform rotation;
	for ( int i = 0; i < 3; i++ ) {
		editVector_t unit = {};
		unit[i] = 1.0;

		const editVector_t turned = EditVector_Add(
			EditVector_Add( EditVector_Multiply( unit, c ),
				EditVector_Multiply( EditVector_Cross( n, unit ), s ) ),
			EditVector_Multiply( n, n[i] * ( 1.0 - c ) ) );
		for ( int j = 0; j < 3; j++ ) {
			rotation.rows[j][i] = turned[j];
		}
	}
	return About( rotation, about );
}

idEditTransform idEditTransform::Scale(
	const idVec3 &factors, const idVec3 &about ) {
	idEditTransform scale;
	for ( int i = 0; i < 3; i++ ) {
		scale.rows[i][i] = factors[i];
	}
	return About( scale, about );
}

idEditTransform idEditTransform::Mirror( int axis, const idVec3 &about ) {
	idVec3 factors( 1.0f, 1.0f, 1.0f );
	factors[axis] = -1.0f;
	return Scale( factors, about );
}

idEditTransform idEditTransform::FromAxis(
	const idMat3 &axis, const idVec3 &origin ) {
	idEditTransform transform;
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			transform.rows[i][j] = axis[j][i];
		}
	}
	transform.offset = EditVector( origin );
	return transform;
}

editVector_t idEditTransform::Direction( const editVector_t &direction ) const {
	return { EditVector_Dot( rows[0], direction ),
		EditVector_Dot( rows[1], direction ),
		EditVector_Dot( rows[2], direction ) };
}

editVector_t idEditTransform::Point( const editVector_t &point ) const {
	return EditVector_Add( Direction( point ), offset );
}

idEditTransform idEditTransform::Then( const idEditTransform &next ) const {
	idEditTransform both;
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			both.rows[i][j] = next.rows[i][0] * rows[0][j]
				+ next.rows[i][1] * rows[1][j] + next.rows[i][2] * rows[2][j];
		}
	}
	both.offset = next.Point( offset );
	return both;
}

double idEditTransform::Determinant() const {
	return EditVector_Dot( rows[0], EditVector_Cross( rows[1], rows[2] ) );
}

bool idEditTransform::CanInvert() const {
	const double determinant = Determinant();
	return std::isfinite( determinant ) && std::fabs( determinant ) > 1e-12;
}

/*
================
idEditTransform::Normal

By the matrix of cofactors, which is the inverse and transposed one times the
determinant. The sign keeps the normal on its side
================
*/
editVector_t idEditTransform::Normal( const editVector_t &normal ) const {
	const editVector_t turned = {
		EditVector_Dot( EditVector_Cross( rows[1], rows[2] ), normal ),
		EditVector_Dot( EditVector_Cross( rows[2], rows[0] ), normal ),
		EditVector_Dot( EditVector_Cross( rows[0], rows[1] ), normal ),
	};
	return EditVector_Multiply( turned, IsMirror() ? -1.0 : 1.0 );
}

idEditTransform idEditTransform::Inverse() const {
	assert( CanInvert() );

	const double                      scale = 1.0 / Determinant();
	const std::array<editVector_t, 3> columns = {
		EditVector_Multiply( EditVector_Cross( rows[1], rows[2] ), scale ),
		EditVector_Multiply( EditVector_Cross( rows[2], rows[0] ), scale ),
		EditVector_Multiply( EditVector_Cross( rows[0], rows[1] ), scale ),
	};

	idEditTransform inverse;
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			inverse.rows[i][j] = columns[j][i];
		}
	}
	inverse.offset = EditVector_Multiply( inverse.Direction( offset ), -1.0 );
	return inverse;
}

bool idEditTransform::IsMove() const {
	return rows == idEditTransform().rows;
}

bool idEditTransform::IsIdentity() const {
	return IsMove() && offset == editVector_t{};
}

bool idEditTransform::IsRotation() const {
	constexpr double EPSILON = 1e-6;

	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j <= i; j++ ) {
			if ( std::fabs( EditVector_Dot( rows[i], rows[j] )
					 - ( i == j ? 1.0 : 0.0 ) )
				> EPSILON ) {
				return false;
			}
		}
	}
	return !IsMirror();
}

/*
==============================================================================

    Primitives

==============================================================================
*/

class idEditPrimitiveTransform {
public:
	idEditPrimitiveTransform( std::string_view text,
		const mapPrimitiveBody_t &body, const editPlacement_t &placement );

	std::optional<editHunks_t> Run();

private:
	std::string_view          text;
	const mapPrimitiveBody_t &body;
	const editPlacement_t    &placement;

	// Of the points in the file. Those of patches and of the old brushes are
	// in the world, turned as the entity is not, and so are textures
	const idEditTransform inFile;

	editHunks_t hunks;
	bool        failed = false;

	void Set(
		const mapNumber_t &number, double value, const mapNumber_t &source );
	void Set( const mapNumber_t &number, double value ) {
		Set( number, value, number );
	}
	void TransformPlane( const mapFace_t &face );
	void TransformPoints( const mapFace_t &face );
	void TransformTexture( const mapFace_t &face );
	void TransformPatch();
};

idEditPrimitiveTransform::idEditPrimitiveTransform( std::string_view text,
	const mapPrimitiveBody_t &body, const editPlacement_t &placement )
	: text( text ),
	  body( body ),
	  placement( placement ),
	  inFile( idEditTransform::Move( -placement.origin )
			  .Then( placement.local )
			  .Then( idEditTransform::Move( placement.newOrigin ) ) ) {}

/*
================
idEditPrimitiveTransform::Set

Change a number. Source is the one it comes from, for the spelling
================
*/
void idEditPrimitiveTransform::Set(
	const mapNumber_t &number, double value, const mapNumber_t &source ) {
	const float rounded = static_cast<float>( value );

	if ( !std::isfinite( rounded ) ) {
		failed = true;
		return;
	}
	if ( rounded == number.value ) {
		return;
	}

	std::string spelling;
	if ( rounded == source.value ) {
		spelling = source.range.In( text );
	} else {
		EditText_AppendNumber( spelling, rounded );
	}
	hunks.push_back( { number.range.begin,
		std::string( number.range.In( text ) ), std::move( spelling ) } );
}

static editVector_t PointOf( const mapNumber_t *numbers ) {
	return { numbers[0].value, numbers[1].value, numbers[2].value };
}

void idEditPrimitiveTransform::TransformPlane( const mapFace_t &face ) {
	const editVector_t normal = PointOf( &face.place[0] );
	const double       d = face.place[3].value;

	if ( placement.local.IsMove() ) {
		Set( face.place[3],
			d - EditVector_Dot( normal, placement.local.Offset() ) );
		return;
	}

	// a point of the plane, wherever it is
	const double squared = EditVector_Dot( normal, normal );
	if ( squared == 0.0 ) {
		return;
	}
	const editVector_t point =
		placement.local.Point( EditVector_Multiply( normal, -d / squared ) );

	editVector_t newNormal = placement.local.Normal( normal );
	newNormal = EditVector_Multiply( newNormal,
		std::sqrt( squared / EditVector_Dot( newNormal, newNormal ) ) );

	for ( int i = 0; i < 3; i++ ) {
		// 6e-17 is what is left of a right angle
		Set( face.place[i],
			std::fabs( newNormal[i] ) < 1e-10 ? 0.0 : newNormal[i] );
	}
	Set( face.place[3], -EditVector_Dot( newNormal, point ) );
}

void idEditPrimitiveTransform::TransformPoints( const mapFace_t &face ) {
	for ( int i = 0; i < 3; i++ ) {
		// their order says where the outside is
		const int          from = inFile.IsMirror() ? 2 - i : i;
		const mapNumber_t *source = &face.place[from * 3];
		const editVector_t point = inFile.Point( PointOf( source ) );

		for ( int j = 0; j < 3; j++ ) {
			Set( face.place[i * 3 + j], point[j], source[j] );
		}
	}
}

/*
================
idEditPrimitiveTransform::TransformTexture

The matrix goes from two axes, which the engine finds from the normal, to the
texture. Follow a point of the side and one step along each axis, and find the
matrix that gives them the same place in the texture again
================
*/
void idEditPrimitiveTransform::TransformTexture( const mapFace_t &face ) {
	// the planes as the engine will have them
	idPlane plane, newPlane;

	if ( body.HasPoints() ) {
		idVec3 points[3], newPoints[3];

		for ( int i = 0; i < 3; i++ ) {
			const editVector_t point = PointOf( &face.place[i * 3] );
			const editVector_t moved = inFile.Point( point );

			for ( int j = 0; j < 3; j++ ) {
				points[i][j] = static_cast<float>( point[j] );
				newPoints[inFile.IsMirror() ? 2 - i : i][j] =
					static_cast<float>( moved[j] );
			}
		}
		plane.FromPoints( points[0], points[1], points[2] );
		newPlane.FromPoints( newPoints[0], newPoints[1], newPoints[2] );
	} else {
		const editVector_t normal = PointOf( &face.place[0] );
		editVector_t       newNormal = placement.local.Normal( normal );
		const double       squared = EditVector_Dot( newNormal, newNormal );
		if ( squared == 0.0 ) {
			return;
		}
		newNormal =
			EditVector_Multiply( newNormal, 1.0 / std::sqrt( squared ) );

		for ( int i = 0; i < 3; i++ ) {
			plane[i] = face.place[i].value;
			newPlane[i] = static_cast<float>( newNormal[i] );
		}
		plane[3] = face.place[3].value;
	}

	idVec3 axes[2], newAxes[2];
	idMapBrushSide::ComputeAxisBase( plane.Normal(), axes[0], axes[1] );
	idMapBrushSide::ComputeAxisBase(
		inFile.IsMove() ? plane.Normal() : newPlane.Normal(), newAxes[0],
		newAxes[1] );

	// a point of the side, as the file has points
	editVector_t point =
		EditVector_Multiply( EditVector( plane.Normal() ), -plane[3] );
	if ( !body.HasPoints() ) {
		point = EditVector_Add( point, EditVector( placement.origin ) );
	}
	const editVector_t newPoint = inFile.Point( point );

	// one step along each axis, along the new axes
	double steps[2][2];
	for ( int i = 0; i < 2; i++ ) {
		const editVector_t step = inFile.Direction( EditVector( axes[i] ) );
		for ( int j = 0; j < 2; j++ ) {
			steps[i][j] = EditVector_Dot( step, EditVector( newAxes[j] ) );
		}
	}
	const double determinant =
		steps[0][0] * steps[1][1] - steps[0][1] * steps[1][0];
	if ( determinant == 0.0 ) {
		return;
	}

	for ( int row = 0; row < 2; row++ ) {
		const mapNumber_t *matrix = &face.matrix[row * 3];
		const double       a = matrix[0].value;
		const double       b = matrix[1].value;

		const double newA = ( a * steps[1][1] - b * steps[0][1] ) / determinant;
		const double newB = ( b * steps[0][0] - a * steps[1][0] ) / determinant;

		// where the point is in the texture, without the shift
		const double before = a * EditVector_Dot( point, EditVector( axes[0] ) )
			+ b * EditVector_Dot( point, EditVector( axes[1] ) );
		const double after =
			newA * EditVector_Dot( newPoint, EditVector( newAxes[0] ) )
			+ newB * EditVector_Dot( newPoint, EditVector( newAxes[1] ) );

		Set( matrix[0], newA );
		Set( matrix[1], newB );
		Set( matrix[2], matrix[2].value + before - after );
	}
}

/*
================
idEditPrimitiveTransform::TransformPatch

A point has its place in the texture with it, there is nothing to lock. Turned
inside out the rows go backwards, as in patchInvert of id's editor
================
*/
void idEditPrimitiveTransform::TransformPatch() {
	for ( int i = 0; i < body.width; i++ ) {
		for ( int j = 0; j < body.height; j++ ) {
			const int from = inFile.IsMirror() ? body.height - 1 - j : j;
			const mapNumber_t *point =
				&body.points[( i * body.height + j ) * 5];
			const mapNumber_t *source =
				&body.points[( i * body.height + from ) * 5];
			const editVector_t moved = inFile.Point( PointOf( source ) );

			for ( int k = 0; k < 3; k++ ) {
				Set( point[k], moved[k], source[k] );
			}
			for ( int k = 3; k < 5; k++ ) {
				Set( point[k], source[k].value, source[k] );
			}
		}
	}
}

std::optional<editHunks_t> idEditPrimitiveTransform::Run() {
	if ( body.IsPatch() ) {
		if ( !inFile.IsIdentity() ) {
			TransformPatch();
		}
	}

	for ( const mapFace_t &face : body.faces ) {
		if ( body.HasPoints() ) {
			if ( !inFile.IsIdentity() ) {
				TransformPoints( face );
			}
		} else {
			TransformPlane( face );
		}

		if ( placement.lockTexture && !inFile.IsIdentity() ) {
			if ( !body.HasMatrix() ) {
				return std::nullopt;
			}
			TransformTexture( face );
		}
	}

	if ( failed ) {
		return std::nullopt;
	}
	return std::move( hunks );
}

std::optional<editHunks_t> EditPrimitive_Transform( std::string_view text,
	const mapPrimitiveBody_t &body, const editPlacement_t &placement ) {
	return idEditPrimitiveTransform( text, body, placement ).Run();
}

std::string EditText_Numbers( std::span<const double> numbers ) {
	std::string text;

	for ( const double number : numbers ) {
		if ( !text.empty() ) {
			text += " ";
		}
		EditText_AppendNumber( text, static_cast<float>( number ) );
	}
	return text;
}
