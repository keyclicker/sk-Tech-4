// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditorCamera.h"
#include "EditorLines.h"

/*
==============================================================================

    Handles, and what a drag of the mouse means

    Only geometry, no level: from where the mouse was and is to a distance, an
    angle or a size. The tool makes an operation of it.

==============================================================================
*/

enum class editorTool_t : uint8_t {
	MOVE,
	ROTATE,
	SCALE,
	BRUSH, // draws a new one
	FACE,  // selects sides of brushes, and moves them
	POINT, // the same for corners, edges and control points
	CUT,   // in two, along a line

	COUNT
};
const char *EditorTool_Name( editorTool_t tool );

// What the user has a hold of. Axes are those of the world
struct editorGrip_t {
	enum type_t : uint8_t {
		LINE,    // move along an axis
		PLANE,   // move in the plane that the axis is the normal of
		RING,    // turn around the axis
		FACE,    // move a side of the bounds, the one across from it stays
		STRETCH, // scale by the axis, to both sides
		WHOLE,   // scale by all of them
		NORMAL   // move along a direction, which is none of the axes
	};

	type_t type = PLANE;
	int    axis = 2;
	int    side = 1;                // of a face, 1 or -1
	idVec3 direction = vec3_origin; // of a normal, of length 1

	bool operator==( const editorGrip_t & ) const = default;
};

// What it comes to, all of it since the beginning
struct editorMotion_t {
	idVec3 by = vec3_origin;
	float  degrees = 0.0f; // around the axis of the grip
	idVec3 factors = idVec3( 1.0f, 1.0f, 1.0f );
	idVec3 about = vec3_origin;

	bool IsNothing() const {
		return by == vec3_origin && degrees == 0.0f
			&& factors == idVec3( 1.0f, 1.0f, 1.0f );
	}
};

struct editorSnap_t {
	float grid = 0.0f;    // units, 0 is off
	float degrees = 0.0f; // the same
};

// The next line of the grid. Any number is one if the grid is off
float EditorSnap_Round( float value, float grid );

/*
==============================================================================

    The handles of a tool around some bounds, in one view

    They are as large on the screen however far away they are.

==============================================================================
*/

class idEditorHandles {
public:
	// They stand around the pivot, only those of sides are at the bounds. The
	// scale is pixels of a unit of the interface
	idEditorHandles( editorTool_t tool, const idEditorCamera &camera,
		const idBounds &bounds, const idVec3 &pivot, float scale );

	std::optional<editorGrip_t> Hit( kitVec_t pixel ) const;
	void AddLines(
		idEditorLines &lines, const std::optional<editorGrip_t> &hot ) const;

private:
	const idEditorCamera     &camera;
	idBounds                  bounds;
	idVec3                    center;
	float                     scale;
	float                     size; // units
	std::vector<editorGrip_t> grips;

	bool IsAlongView( int axis ) const;
	idVec3 FaceCenter( const editorGrip_t &grip ) const;
	std::array<idVec3, 4> PlaneCorners( int axis ) const;
	std::vector<idVec3> RingPoints( int axis ) const;
	std::optional<float> PixelsTo(
		const editorGrip_t &grip, kitVec_t pixel ) const;
};

/*
==============================================================================

    A drag, from its first point on

==============================================================================
*/

class idEditorDrag {
public:
	// The bounds are those of what is dragged. The anchor is the point that
	// the mouse has a hold of or that it turns around, and the reference the
	// one that comes to lie on the grid
	idEditorDrag( editorGrip_t grip, kitVec_t start, const idBounds &bounds,
		const idVec3 &anchor, const idVec3 &reference );

	const editorGrip_t &Grip() const { return grip; }

	editorMotion_t To( const idEditorCamera &camera, kitVec_t pixel,
		const editorSnap_t &snap );
	// Instead of the mouse: units, degrees, a factor, or the size of a face
	editorMotion_t ToNumber( float number ) const;

private:
	editorGrip_t grip;
	kitVec_t     start;
	idBounds     bounds;
	idVec3       anchor;
	idVec3       reference;

	kitVec_t       last;          // for whole turns
	float          turned = 0.0f; // degrees
	editorMotion_t motion;        // the last that made sense

	void MoveTo( const idEditorCamera &camera, kitVec_t pixel, float grid );
	void TurnTo( const idEditorCamera &camera, kitVec_t pixel, float step );
	void ScaleTo( const idEditorCamera &camera, kitVec_t pixel, float grid );
	idVec3 Slide( const idEditorCamera &camera, kitVec_t pixel ) const;
	void SetFace( float distance, float grid );
};
