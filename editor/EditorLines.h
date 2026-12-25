// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <span>
#include <vector>

#include "EditorCamera.h"

/*
==============================================================================

    Lines over a picture

    The grid, outlines, the size of a light, handles: whatever the engine
    doesn't draw. Here it is only data, editor/webgpu/ draws it. Widths are in
    pixels, however far away a line is.

==============================================================================
*/

// Goes to the GPU as it is
struct editorLine_t {
	idVec3     from;
	kitColor_t color;
	idVec3     to;
	float      width;

	bool operator==( const editorLine_t & ) const = default;
};
static_assert( sizeof( editorLine_t ) == 32 );

struct editorCorner_t {
	idVec3     xyz;
	kitColor_t color;

	bool operator==( const editorCorner_t & ) const = default;
};
static_assert( sizeof( editorCorner_t ) == 16 );

class idEditorLines {
public:
	void Clear() {
		lines.clear();
		triangles.clear();
	}

	void Reserve( size_t numLines ) { lines.reserve( numLines ); }

	void Line( const idVec3 &from, const idVec3 &to, kitColor_t color,
		float width = 1.0f ) {
		lines.push_back( { from, color, to, width } );
	}
	// two points for each
	void Segments(
		std::span<const idVec3> points, kitColor_t color, float width = 1.0f );
	void Box( const idBounds &bounds, const idVec3 &origin, const idMat3 &axis,
		kitColor_t color, float width = 1.0f );
	// around the first of two directions that are given
	void Circle( const idVec3 &center, const idVec3 &x, const idVec3 &y,
		float radius, kitColor_t color, float width = 1.0f );

	void Triangle(
		const idVec3 &a, const idVec3 &b, const idVec3 &c, kitColor_t color );
	// a cone, or a solid box around a point
	void Cone(
		const idVec3 &tip, const idVec3 &base, float radius, kitColor_t color );
	void Cube( const idVec3 &center, const idMat3 &axis, float half,
		kitColor_t color );

	bool operator==( const idEditorLines & ) const = default;

	const std::vector<editorLine_t> &Lines() const { return lines; }
	const std::vector<editorCorner_t> &Triangles() const { return triangles; }

private:
	std::vector<editorLine_t>   lines;
	std::vector<editorCorner_t> triangles;
};
