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

#pragma once

#include <array>
#include <optional>
#include <span>
#include <string_view>

#include "EditMapParser.h"
#include "EditText.h"

/*
==============================================================================

    Transformations of brushes and patches

    A matrix and an offset. In double precision, as in id's editor: maps are
    large and numbers in them are floats.

    Taken from EditorBrushPrimit.cpp of id's editor: that a texture is locked
    by following three points of the plane through the transformation. There
    the points were in a parallel plane through the origin, which only works
    for moves and turns. Here they are on the side itself, so scaling and
    shearing work too.

==============================================================================
*/

using editVector_t = std::array<double, 3>;

editVector_t EditVector( const idVec3 &vector );
double EditVector_Dot( const editVector_t &a, const editVector_t &b );
editVector_t EditVector_Cross( const editVector_t &a, const editVector_t &b );
editVector_t EditVector_Add( const editVector_t &a, const editVector_t &b );
editVector_t EditVector_Multiply( const editVector_t &vector, double factor );

class idEditTransform {
public:
	idEditTransform() = default; // changes nothing

	static idEditTransform Move( const idVec3 &distance );
	// Counterclockwise when the axis points at you, as the yaw of idAngles.
	// Right angles are exact
	static idEditTransform Rotate(
		const idVec3 &axis, double degrees, const idVec3 &about );
	static idEditTransform Scale( const idVec3 &factors, const idVec3 &about );
	// swap what is left and right of a plane through a point. Axis is 0-2
	static idEditTransform Mirror( int axis, const idVec3 &about );
	// from the space of an entity into the world: rows as in "rotation"
	static idEditTransform FromAxis( const idMat3 &axis, const idVec3 &origin );

	// this one first, then the next
	idEditTransform Then( const idEditTransform &next ) const;
	// only if CanInvert
	idEditTransform Inverse() const;

	editVector_t Point( const editVector_t &point ) const;
	editVector_t Direction( const editVector_t &direction ) const;

	double Determinant() const;
	bool CanInvert() const;
	bool IsMove() const; // nothing but an offset
	bool IsIdentity() const;
	bool IsRotation() const; // no scale and no mirror, the offset is ignored
	// turns inside out
	bool IsMirror() const { return Determinant() < 0.0; }

	const editVector_t &Offset() const { return offset; }
	// a normal of a plane, which is not a direction. Not of length 1
	editVector_t Normal( const editVector_t &normal ) const;

private:
	std::array<editVector_t, 3> rows = { { { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 },
		{ 0.0, 0.0, 1.0 } } };
	editVector_t                offset = {};
};

// where a primitive goes
struct editPlacement_t {
	idEditTransform local;       // from its entity to the new one
	idVec3          origin;      // of its entity
	idVec3          newOrigin;   // of the new one
	bool            lockTexture; // or let it stay in the world
};

// The hunks that transform the text of a primitive. A number that stays the
// same float keeps its spelling. Nothing if a number would leave the range of
// floats, or if a texture can't be locked: brushes of Quake have no matrix
std::optional<editHunks_t> EditPrimitive_Transform( std::string_view text,
	const mapPrimitiveBody_t &body, const editPlacement_t &placement );

// "x y z" and other lists of numbers in the value of a key
std::string EditText_Numbers( std::span<const double> numbers );
