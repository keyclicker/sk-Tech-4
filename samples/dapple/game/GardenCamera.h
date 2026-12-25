// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Garden.h"

/*
==============================================================================

    How the garden is looked at

    From one side, above, and far away with a narrow lens, as one looks at a
    model on a table. Places on the screen are from 0 to 1, down to the lower
    right corner, like those of the mouse.

==============================================================================
*/

class idGardenCamera {
public:
	// Show all of a board with the path of its sun, in a window of this shape.
	void Frame( const idGarden &garden, float aspect );

	idVec2 Project( const idVec3 &place ) const;      // place is in the world
	idVec2 GroundBelow( const idVec2 &screen ) const; // in cells

	// This many cells farther away than the middle of the board.
	idVec3 PlaceBehind( const idVec2 &screen, float cells ) const;

	void ToRenderView( renderView_t &view ) const;

	const idVec3 &Origin() const { return origin; }
	const idMat3 &Axis() const { return axis; }
	float Aspect() const { return tanX / tanY; }

	// Of a cell in the middle, where 1 is the height of the screen.
	float CellHeight() const { return 0.5f / ( distance * tanY ); }

	// what faces the camera
	static constexpr float FACING = 45.0f;

private:
	// From the eye through the screen, one long along the view.
	idVec3 Ray( const idVec2 &screen ) const;

	idVec3 origin = vec3_origin;
	idMat3 axis = mat3_identity;
	float  tanX = 1.0f; // of half the angle
	float  tanY = 1.0f;
	float  distance = 1.0f; // to the middle, in cells
};
