// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditPrimitive.h"

/*
==============================================================================

    Shapes of patches

    A patch is seen from where its columns go to the right and its rows go up.
    Every second point is on the surface, and those between pull it.

==============================================================================
*/

enum class editPatchShape_t {
	FLAT,
	BEVEL,   // a quarter of a tube
	ENDCAP,  // half of one, with legs
	CYLINDER // all of it
};

struct editPatchBox_t {
	editPatchShape_t shape = editPatchShape_t::FLAT;
	idBounds         bounds;
	int              axis = 2;     // along the tube, or where a flat one looks
	int              quarters = 0; // turned around the axis, counterclockwise
	bool             isInside = false; // seen from there
};

// The patch that fills a box. A flat one lies on the lower side of it
editPatch_t EditPatch_InBox( const editPatchBox_t &box,
	const std::string &material, const editTextureSize_t &size = {} );

// look from the other side
void EditPatch_Flip( editPatch_t &patch );

// The curve at both ends of a tube, filled. Or, for each quarter, what is
// between it and the corner that a box would have there. Nothing if the ends
// are straight. The origin is that of the entity
std::vector<editPatch_t> EditPatch_Caps( const editPatch_t &patch,
	bool isCorner, const idVec3 &origin, const std::string &material,
	const editTextureSize_t &size = {} );

// More columns or rows leave the surface exactly as it is. With fewer it is as
// near as it gets. Both are odd and 3 or more
void EditPatch_Resize( editPatch_t &patch, int width, int height );
