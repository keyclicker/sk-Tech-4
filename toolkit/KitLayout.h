// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "KitTree.h"

/*
==============================================================================

    Layout

    Gives every node its rectangle, in whole pixels, so an edge is never
    blurred. Rows and columns, one inside of the other, are all there is:

    - FIT nodes are as large as their content. If the room is too small they
      give it up together, down to what they need at least
    - FIXED nodes are what they are
    - GROW nodes share what is left by their weights

    Widths come first and heights after them, as wrapped text has a height
    only when its width is known. Each is one pass up and one pass down, so
    the time grows with the number of nodes and nothing else.

==============================================================================
*/

struct kitLayoutView_t {
	float width = 0.0f; // pixels
	float height = 0.0f;
	float scale = 1.0f; // pixels of a unit
};

void KitLayout(
	idKitTree &tree, idKitTextSource &text, const kitLayoutView_t &view );

// Units to whole pixels. All that is a line stays visible
inline float KitPixels( float units, float scale ) {
	const float pixels = std::round( units * scale );
	return pixels == 0.0f && units > 0.0f ? 1.0f : pixels;
}

// A node without its padding
kitRect_t KitInnerRect( const kitNode_t &node, float scale );

// units, of an icon beside a text
constexpr float KIT_ICON_SIZE = 14.0f;
constexpr float KIT_ICON_GAP = 4.0f;

// units, between a text and the value behind it
constexpr float KIT_VALUE_GAP = 12.0f;

// Where the thumb of a scroll bar is, in pixels from its top
struct kitThumb_t {
	float begin = 0.0f;
	float length = 0.0f;
};
kitThumb_t KitThumb( float height, kitBar_t bar, float scale );
