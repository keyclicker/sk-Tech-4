// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditorLines.h"

// The corners of a box: bit i of a number is set if it is at the upper end
// along axis i
static std::array<idVec3, 8> Corners(
	const idBounds &bounds, const idVec3 &origin, const idMat3 &axis ) {
	std::array<idVec3, 8> corners;
	for ( int i = 0; i < 8; i++ ) {
		const idVec3 corner( bounds[i & 1].x, bounds[( i >> 1 ) & 1].y,
			bounds[( i >> 2 ) & 1].z );
		corners[i] = origin + corner * axis;
	}
	return corners;
}

void idEditorLines::Segments(
	std::span<const idVec3> points, kitColor_t color, float width ) {
	for ( size_t i = 0; i + 1 < points.size(); i += 2 ) {
		Line( points[i], points[i + 1], color, width );
	}
}

void idEditorLines::Box( const idBounds &bounds, const idVec3 &origin,
	const idMat3 &axis, kitColor_t color, float width ) {
	const std::array<idVec3, 8> corners = Corners( bounds, origin, axis );
	for ( int i = 0; i < 8; i++ ) {
		for ( int bit = 1; bit < 8; bit <<= 1 ) {
			if ( !( i & bit ) ) {
				Line( corners[i], corners[i | bit], color, width );
			}
		}
	}
}

void idEditorLines::Circle( const idVec3 &center, const idVec3 &x,
	const idVec3 &y, float radius, kitColor_t color, float width ) {
	constexpr int NUM = 48;

	const auto point = [&]( int i ) {
		const float angle = idMath::TWO_PI * static_cast<float>( i ) / NUM;
		return center
			+ ( x * idMath::Cos( angle ) + y * idMath::Sin( angle ) ) * radius;
	};
	for ( int i = 0; i < NUM; i++ ) {
		Line( point( i ), point( i + 1 ), color, width );
	}
}

void idEditorLines::Triangle(
	const idVec3 &a, const idVec3 &b, const idVec3 &c, kitColor_t color ) {
	triangles.insert(
		triangles.end(), { { a, color }, { b, color }, { c, color } } );
}

void idEditorLines::Cone(
	const idVec3 &tip, const idVec3 &base, float radius, kitColor_t color ) {
	constexpr int NUM = 12;

	idVec3 forward = tip - base;
	forward.Normalize();
	idVec3 x, y;
	forward.NormalVectors( x, y );

	const auto point = [&]( int i ) {
		const float angle = idMath::TWO_PI * static_cast<float>( i ) / NUM;
		return base
			+ ( x * idMath::Cos( angle ) + y * idMath::Sin( angle ) ) * radius;
	};
	for ( int i = 0; i < NUM; i++ ) {
		Triangle( tip, point( i ), point( i + 1 ), color );
		Triangle( base, point( i + 1 ), point( i ), color );
	}
}

void idEditorLines::Cube(
	const idVec3 &center, const idMat3 &axis, float half, kitColor_t color ) {
	static constexpr int SIDES[6][4] = { { 0, 2, 6, 4 }, { 1, 5, 7, 3 },
		{ 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 6, 7, 5 } };

	const std::array<idVec3, 8> corners =
		Corners( idBounds( vec3_origin ).Expand( half ), center, axis );
	for ( const auto &side : SIDES ) {
		Triangle( corners[side[0]], corners[side[1]], corners[side[2]], color );
		Triangle( corners[side[0]], corners[side[2]], corners[side[3]], color );
	}
}
