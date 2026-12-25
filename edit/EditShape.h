// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditPrimitive.h"
#include "EditResult.h"
#include "EditTransform.h"

/*
==============================================================================

    Other shapes for a brush

    A brush is convex, so not every place is one for its corners. What would
    break it is refused with a reason, and nothing is repaired in silence.

    Sides that turn keep their texture, turned with them. See
    EditTexture_Continue. The origin is that of the entity.

==============================================================================
*/

// The corners, each of them once, and which of them a side has
struct editCorners_t {
	std::vector<editVector_t>     places;
	std::vector<std::vector<int>> sides; // in the order of a winding

	// -1 if there is none
	int Find( const editVector_t &place, double epsilon ) const;
};

// Better than those of EditBrush_Windings, which are cut out of the whole world
// in floats: beside a slope they can be a hundredth away
editCorners_t EditBrush_Corners( const editBrush_t &brush );
// The same windings with these corners
std::vector<idFixedWinding> EditBrush_SharpWindings( const editBrush_t &brush );

// Some corners go somewhere, the others stay. What is no longer flat becomes
// several sides, and corners that come together become one
editResult_t<editBrush_t> EditBrush_MoveCorners( const editBrush_t &brush,
	const idVec3 &origin, const std::vector<int> &moved,
	const editVector_t &by );
// Along its normal, however the way goes. The others grow and shrink with it
editResult_t<editBrush_t> EditBrush_MoveSides( const editBrush_t &brush,
	const std::vector<int> &sides, const editVector_t &by );

enum class editCut_t {
	CUT,    // there is a part on both sides of the plane
	BEHIND, // all of it is
	FRONT
};
editCut_t EditBrush_TestCut( const editBrush_t &brush, const idPlane &plane );
// What is behind the plane. The new side looks like the one that looks most
// into its direction, or has a material of its own
editResult_t<editBrush_t> EditBrush_Cut( const editBrush_t &brush,
	const idVec3 &origin, const idPlane &plane,
	const editSide_t *look = nullptr );
