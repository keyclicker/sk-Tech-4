// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>

#include "EditorCamera.h"
#include "EditorGeometry.h"

/*
==============================================================================

    What a ray hits

    Against the shapes of the document, in the world. A model is not in them,
    the scene knows how to ask the renderer for that.

==============================================================================
*/

struct editorHit_t {
	editorPlace_t place;
	int           surface = -1; // the side of a brush
	float         distance = 0.0f;
};

// whether the surfaces of a material can be hit
using editorCanHit_t = std::function<bool( int material )>;

// Everything on the way, the nearest first. Each shape is there once
std::vector<editorHit_t> EditorPicking_Hits( const idEditorGeometry &geometry,
	const editorRay_t &ray, const editorCanHit_t &canHit );

// How many pixels a line is from one, nothing if it is behind the camera
std::optional<float> EditorPicking_LineDistance( const idEditorCamera &camera,
	const idVec3 &from, const idVec3 &to, kitVec_t pixel );

// The part of the viewport that a box covers, in pixels. Nothing if some of it
// is behind the camera
std::optional<kitRect_t> EditorPicking_RectOf( const idEditorCamera &camera,
	const idBounds &bounds, const idVec3 &origin, const idMat3 &axis );

// Where a ray comes into a box that is somewhere. Zero if it starts there
std::optional<float> EditorPicking_HitBox( const idBounds &bounds,
	const idVec3 &origin, const idMat3 &axis, const editorRay_t &ray );
