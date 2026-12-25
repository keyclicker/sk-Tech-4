// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

#include "EditPrimitive.h"
#include "EditTransform.h"

/*
==============================================================================

    How a texture lies on a side of a brush or on a patch

    Two numbers for each point say where it is in the image, and whole ones are
    at its edges. What changes the look of a surface is a change of these
    numbers alone, so it is the same for a side, where a matrix makes them, and
    for a patch, where each point has its own.

    Right and up are as one sees the side from outside. Up on a floor or a
    ceiling, and their right, are what ComputeAxisBase of the engine takes.

==============================================================================
*/

using editPair_t = std::array<double, 2>;

// The scale is 1 on a new brush. A negative one mirrors
struct editTextureLayout_t {
	editPair_t scale = { 1.0, 1.0 };
	double     degrees = 0.0; // counterclockwise
	// along its own edges, to the right and up. Units, less than one image
	editPair_t shift = { 0.0, 0.0 };
};

// From numbers to other numbers
struct editTextureChange_t {
	std::array<editPair_t, 2> rows = { { { 1.0, 0.0 }, { 0.0, 1.0 } } };
	editPair_t                shift = { 0.0, 0.0 };

	editPair_t operator()( const editPair_t &st ) const;
};

// squeezed into a line, there is no image to change then
bool EditTexture_IsFlat( const editSide_t &side );

class idEditTexture {
public:
	// Not if it is flat. The origin is that of the entity: textures are laid
	// out in the world
	idEditTexture( const editSide_t &side, const idFixedWinding &winding,
		const idVec3 &origin, const editTextureSize_t &size );
	// as if it was flat
	idEditTexture( const editPatch_t &patch, const editTextureSize_t &size );

	editTextureLayout_t Layout() const;

	// The middle of the surface keeps its place in the image, unless the image
	// is moved

	// to the right and up, as one sees the surface, or along the image
	editTextureChange_t Move( const editPair_t &by ) const;
	editTextureChange_t Slide( const editPair_t &by ) const;
	editTextureChange_t Rotate( double degrees ) const;
	editTextureChange_t Scale( const editPair_t &factors ) const;
	// so that a number of images fit onto it
	editTextureChange_t Fit( const editPair_t &times ) const;
	// all but the shift
	editTextureChange_t Lay( const editTextureLayout_t &layout ) const;

private:
	editTextureSize_t size;

	// An image on the surface, in units: the way along its upper edge and
	// along its left one. To the right and down, as the engine has the axes
	std::array<editPair_t, 2> edges;
	editPair_t                start = { 0.0, 0.0 }; // numbers at 0 0
	editPair_t                low;
	editPair_t                high; // of the numbers there are

	editPair_t Middle() const;
	void AddNumbers( const editPair_t &st );
	// the same points with an image that has other edges
	editTextureChange_t Exchange(
		const std::array<editPair_t, 2> &newEdges ) const;
};

void EditTexture_Apply( editSide_t &side, const editTextureChange_t &change );
void EditTexture_Apply( editPatch_t &patch, const editTextureChange_t &change );

/*
==============================================================================

    Over an edge

==============================================================================
*/

// A side that a texture comes from. Everything is in the world, but turned as
// the brush is in the file
struct editTextureSource_t {
	idPlane     plane;
	idVec3      texture[2];
	std::string material;
	idVec3      middle;
};

editTextureSource_t EditTexture_Source(
	const editSide_t &side, const idVec3 &origin, const idVec3 &middle );

// Go on with a texture as if the surfaces were one sheet, folded where their
// planes meet. On a parallel plane it is where it was
void EditTexture_Continue(
	editSide_t &side, const idVec3 &origin, const editTextureSource_t &source );
// A patch begins at the edge that lies on the side and is unrolled from there.
// If none does, or all of it does, the texture is projected onto it
void EditTexture_Continue( editPatch_t &patch, const idVec3 &origin,
	const editTextureSource_t &source );
