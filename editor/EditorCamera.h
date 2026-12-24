// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include "../edit/precompiled.h"
#include "../toolkit/KitTypes.h"

/*
==============================================================================

    From where a viewport looks

    The camera flies through the level with a perspective. The others look
    along an axis and have none, as on a drawing. Pixels are those of the
    viewport, from its top left corner.

==============================================================================
*/

enum class editorViewKind_t : uint8_t {
	CAMERA,
	TOP,
	FRONT,
	SIDE,

	COUNT
};
const char *EditorView_Name( editorViewKind_t kind );

struct editorRay_t {
	idVec3 start;
	idVec3 direction; // of length 1

	idVec3 At( float distance ) const { return start + direction * distance; }

	// how far it is to a plane, nothing if it is behind or alongside
	std::optional<float> Hit( const idPlane &plane ) const;
	// the point of a line that is the nearest to this one, as a distance on it
	std::optional<float> NearestOn(
		const idVec3 &origin, const idVec3 &line ) const;
};

class idEditorCamera {
public:
	static constexpr float NEAR_PLANE = 3.0f; // r_znear

	explicit idEditorCamera( editorViewKind_t kind = editorViewKind_t::CAMERA );

	editorViewKind_t Kind() const { return kind; }
	void SetKind( editorViewKind_t newKind );
	bool IsFlat() const { return kind != editorViewKind_t::CAMERA; }

	// of the viewport
	void SetSize( float newWidth, float newHeight ) {
		width = newWidth;
		height = newHeight;
	}
	float Width() const { return width; }
	float Height() const { return height; }

	const idVec3 &Origin() const { return origin; }
	void SetOrigin( const idVec3 &newOrigin ) { origin = newOrigin; }
	const idAngles &Angles() const { return angles; }
	void SetAngles( const idAngles &newAngles );
	// how many units are in a pixel, of a flat one
	float Zoom() const { return zoom; }
	void SetZoom( float newZoom );

	// rows: where it looks, left, up
	idMat3 Axis() const;
	float FovX() const; // degrees
	float FovY() const;

	editorRay_t RayAt( kitVec_t pixel ) const;
	// nothing if it is behind the camera
	std::optional<kitVec_t> Project( const idVec3 &point ) const;
	// units that a pixel covers there
	float UnitsPerPixel( const idVec3 &point ) const;

	// Rows, from the world into clip space, z as in OpenGL. The same numbers as
	// the engine has, so depths can be compared
	std::array<idVec4, 4> Matrix() const;

	//
	// Moving
	//

	// The level follows the mouse. The depth of a camera is that of the point
	void Pan( kitVec_t pixels, const idVec3 &about );
	void Look( kitVec_t pixels ); // turn the head
	void Orbit( kitVec_t pixels, const idVec3 &about );
	void Fly( const idVec3 &direction ); // forward, left, up, in units
	// Closer by so many steps, to what is at a pixel
	void Dolly( float steps, kitVec_t pixel, float distance );
	// See all of something
	void Frame( const idBounds &bounds );

private:
	editorViewKind_t kind;
	idVec3           origin = vec3_origin;
	idAngles         angles = ang_zero;
	float            zoom = 1.0f;
	float            width = 1.0f;
	float            height = 1.0f;

	idVec3 Local( const idVec3 &point ) const;
};
