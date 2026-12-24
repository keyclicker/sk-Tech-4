// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "KitTypes.h"

/*
==============================================================================

    What a picture is made of

    Everything is a rectangle that the GPU cuts to shape: a box with a border
    and corners, a shadow, a letter from the atlas or an image. They are drawn
    in their order, most of the time with a single call.

==============================================================================
*/

enum class kitShape_t : uint8_t {
	BOX,
	SHADOW,
	GLYPH,
	IMAGE
};

// Goes to the GPU as it is, toolkit/webgpu/kit.wgsl reads it. Pixels
struct kitQuad_t {
	kitRect_t  rect;
	int16_t    clip[4];   // left, top, right, bottom
	uint16_t   source[4]; // of a glyph in the atlas: left, top, width, height
	kitColor_t fill;
	kitColor_t line;
	uint8_t    corner[4]; // sizes, clockwise from the top left one
	uint8_t    lineWidth;
	kitShape_t shape;
	uint8_t    softness; // of a shadow
	uint8_t    cuts;     // corners that are cut off, the others are round
};
static_assert( sizeof( kitQuad_t ) == 48 );

struct kitBox_t {
	kitColor_t fill;
	kitColor_t line;
	float      lineWidth = 0.0f;
	float      corner = 0.0f;         // size
	uint8_t    corners = KIT_CORNERS; // that are not square
	uint8_t    cuts = 0;              // that are cut off
};

// quads in a row that use the same image, or none
struct kitBatch_t {
	kitImage_t image = KIT_NO_IMAGE;
	int        first = 0;
	int        num = 0;
};

class idKitDrawList {
public:
	void Clear();

	// Nothing is drawn outside of it, until the next call
	void SetClip( const kitRect_t &rect );

	void Box( const kitRect_t &rect, const kitBox_t &box );

	// Around a box of that size, blurred by softness on every side
	void Shadow(
		const kitRect_t &rect, kitColor_t color, float softness, float corner );

	void Glyph(
		const kitRect_t &rect, uint16_t x, uint16_t y, kitColor_t color );

	void Image( const kitRect_t &rect, kitImage_t image, float corner );

	const std::vector<kitQuad_t> &Quads() const { return quads; }
	const std::vector<kitBatch_t> &Batches() const { return batches; }

private:
	std::vector<kitQuad_t>  quads;
	std::vector<kitBatch_t> batches;
	kitRect_t               clip;

	kitQuad_t *Add( const kitRect_t &rect, kitShape_t shape,
		kitImage_t image = KIT_NO_IMAGE );
};
