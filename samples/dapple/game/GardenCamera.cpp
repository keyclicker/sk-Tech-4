// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenCamera.h"

/*
================
idGardenCamera::Frame
================
*/
void idGardenCamera::Frame( const idGarden &garden, float aspect ) {
	constexpr float LOOKS_DOWN = 37.0f;
	constexpr float LENS = 0.21f; // the tangent of half the angle

	// what has to be seen, in cells, from the middle of the picture
	const float sunWay = garden.SunPosition( 0.5f ).Length();
	const float halfWidth = sunWay + 0.5f;
	const float halfHeight = sunWay * 0.66f + 1.7f;
	const float lift = sunWay * 0.15f - 0.1f;

	axis = idAngles( LOOKS_DOWN, FACING, 0.0f ).ToMat3();

	tanY = LENS;
	tanX = LENS * aspect;
	distance = Max( halfWidth / tanX, halfHeight / tanY );

	const idVec3 middle = axis[2] * lift;
	origin = ( middle - axis[0] * distance ) * GARDEN_CELL;
}

idVec2 idGardenCamera::Project( const idVec3 &place ) const {
	const idVec3 way = place - origin;
	const float  depth = Max( way * axis[0], 1.0f );

	return idVec2( 0.5f - 0.5f * ( way * axis[1] ) / ( depth * tanX ),
		0.5f - 0.5f * ( way * axis[2] ) / ( depth * tanY ) );
}

idVec3 idGardenCamera::Ray( const idVec2 &screen ) const {
	return axis[0] + axis[1] * ( tanX * ( 1.0f - 2.0f * screen.x ) )
		+ axis[2] * ( tanY * ( 1.0f - 2.0f * screen.y ) );
}

/*
================
idGardenCamera::GroundBelow

The camera looks down, but the upper corners of a tall window see the sky.
They go to a place far behind the board
================
*/
idVec2 idGardenCamera::GroundBelow( const idVec2 &screen ) const {
	const idVec3 way = Ray( screen );
	const float  down = Min( way.z, -0.01f );

	return ( origin - way * ( origin.z / down ) ).ToVec2() / GARDEN_CELL;
}

idVec3 idGardenCamera::PlaceBehind( const idVec2 &screen, float cells ) const {
	return origin + Ray( screen ) * ( ( distance + cells ) * GARDEN_CELL );
}

void idGardenCamera::ToRenderView( renderView_t &view ) const {
	view.width = SCREEN_WIDTH;
	view.height = SCREEN_HEIGHT;
	view.fov_x = RAD2DEG( 2.0f * idMath::ATan( tanX ) );
	view.fov_y = RAD2DEG( 2.0f * idMath::ATan( tanY ) );
	view.vieworg = origin;
	view.viewaxis = axis;
}
