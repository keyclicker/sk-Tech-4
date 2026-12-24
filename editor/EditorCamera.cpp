// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditorCamera.h"

constexpr float FOV = 80.0f;         // of the longer side
constexpr float LOOK_SPEED = 0.15f;  // degrees for a pixel
constexpr float MAX_PITCH = 89.0f;   // straight up has no left
constexpr float FAR_AWAY = 65536.0f; // a map ends before
constexpr float MIN_ZOOM = 0.01f;
constexpr float MAX_ZOOM = 200.0f;

const char *EditorView_Name( editorViewKind_t kind ) {
	static constexpr const char *NAMES[] = { "Camera", "Top", "Front", "Side" };
	static_assert(
		std::size( NAMES ) == static_cast<size_t>( editorViewKind_t::COUNT ) );
	return NAMES[static_cast<size_t>( kind )];
}

/*
==============================================================================

    Rays

==============================================================================
*/

std::optional<float> editorRay_t::Hit( const idPlane &plane ) const {
	const float slope = plane.Normal() * direction;
	if ( idMath::Fabs( slope ) < 1e-6f ) {
		return std::nullopt;
	}
	const float distance = -plane.Distance( start ) / slope;
	return distance >= 0.0f ? std::optional( distance ) : std::nullopt;
}

std::optional<float> editorRay_t::NearestOn(
	const idVec3 &origin, const idVec3 &line ) const {
	const idVec3 between = start - origin;
	const float  across = direction * line;
	const float  square = line * line;
	const float  down = square - across * across;

	if ( down < 1e-5f * square ) {
		return std::nullopt; // it looks along the line
	}
	return ( between * line - ( between * direction ) * across ) / down;
}

/*
==============================================================================

    idEditorCamera

==============================================================================
*/

idEditorCamera::idEditorCamera( editorViewKind_t kind ) : kind( kind ) {}

void idEditorCamera::SetKind( editorViewKind_t newKind ) {
	kind = newKind;
}

void idEditorCamera::SetAngles( const idAngles &newAngles ) {
	angles = newAngles;
	angles.pitch = idMath::ClampFloat( -MAX_PITCH, MAX_PITCH, angles.pitch );
	angles.yaw = idMath::AngleNormalize180( angles.yaw );
}

void idEditorCamera::SetZoom( float newZoom ) {
	zoom = idMath::ClampFloat( MIN_ZOOM, MAX_ZOOM, newZoom );
}

idMat3 idEditorCamera::Axis() const {
	switch ( kind ) {
		// north is up, as on a map
		case editorViewKind_t::TOP:
			return idMat3(
				idVec3( 0, 0, -1 ), idVec3( -1, 0, 0 ), idVec3( 0, 1, 0 ) );
		case editorViewKind_t::FRONT:
			return idMat3(
				idVec3( 0, 1, 0 ), idVec3( -1, 0, 0 ), idVec3( 0, 0, 1 ) );
		case editorViewKind_t::SIDE:
			return idMat3(
				idVec3( -1, 0, 0 ), idVec3( 0, -1, 0 ), idVec3( 0, 0, 1 ) );
		default: return angles.ToMat3();
	}
}

float idEditorCamera::FovX() const {
	if ( width >= height ) {
		return FOV;
	}
	return RAD2DEG(
		2.0f * idMath::ATan( tanf( DEG2RAD( FOV ) * 0.5f ) * width / height ) );
}

float idEditorCamera::FovY() const {
	return RAD2DEG( 2.0f
		* idMath::ATan( tanf( DEG2RAD( FovX() ) * 0.5f ) * height / width ) );
}

/*
================
idEditorCamera::RayAt
================
*/
editorRay_t idEditorCamera::RayAt( kitVec_t pixel ) const {
	const idMat3 axis = Axis();
	const float  right = pixel.x - width * 0.5f;
	const float  down = pixel.y - height * 0.5f;

	if ( IsFlat() ) {
		return { origin - axis[0] * FAR_AWAY - axis[1] * ( right * zoom )
				- axis[2] * ( down * zoom ),
			axis[0] };
	}

	const float slope = 2.0f * tanf( DEG2RAD( FovX() ) * 0.5f ) / width;
	idVec3      direction =
		axis[0] - axis[1] * ( right * slope ) - axis[2] * ( down * slope );
	direction.Normalize();
	return { origin, direction };
}

// ahead, to the left, up
idVec3 idEditorCamera::Local( const idVec3 &point ) const {
	const idMat3 axis = Axis();
	const idVec3 offset = point - origin;
	return idVec3( axis[0] * offset, axis[1] * offset, axis[2] * offset );
}

std::optional<kitVec_t> idEditorCamera::Project( const idVec3 &point ) const {
	const idVec3 local = Local( point );

	if ( IsFlat() ) {
		return kitVec_t{ width * 0.5f - local.y / zoom,
			height * 0.5f - local.z / zoom };
	}
	if ( local.x < NEAR_PLANE ) {
		return std::nullopt;
	}
	const float slope = 2.0f * tanf( DEG2RAD( FovX() ) * 0.5f ) / width;
	return kitVec_t{ width * 0.5f - local.y / ( local.x * slope ),
		height * 0.5f - local.z / ( local.x * slope ) };
}

float idEditorCamera::UnitsPerPixel( const idVec3 &point ) const {
	if ( IsFlat() ) {
		return zoom;
	}
	const float depth = std::max( ( point - origin ) * Axis()[0], NEAR_PLANE );
	return depth * 2.0f * tanf( DEG2RAD( FovX() ) * 0.5f ) / width;
}

/*
================
idEditorCamera::Matrix

See R_SetupProjection for the camera
================
*/
std::array<idVec4, 4> idEditorCamera::Matrix() const {
	const idMat3 axis = Axis();

	// forward, left, up into right, up, back
	const idVec3 eye[3] = { -axis[1], axis[2], -axis[0] };
	const auto   row = [&]( int i, float scale, float offset = 0.0f ) {
        return idVec4( eye[i].x * scale, eye[i].y * scale, eye[i].z * scale,
			  -( eye[i] * origin ) * scale + offset );
	};

	if ( IsFlat() ) {
		return { row( 0, 2.0f / ( width * zoom ) ),
			row( 1, 2.0f / ( height * zoom ) ), row( 2, -1.0f / FAR_AWAY ),
			idVec4( 0, 0, 0, 1 ) };
	}

	const float x = tanf( DEG2RAD( FovX() ) * 0.5f );
	const float y = tanf( DEG2RAD( FovY() ) * 0.5f );
	return { row( 0, 1.0f / x ), row( 1, 1.0f / y ),
		row( 2, -0.999f, -2.0f * NEAR_PLANE ), row( 2, -1.0f ) };
}

/*
==============================================================================

    Moving

==============================================================================
*/

void idEditorCamera::Pan( kitVec_t pixels, const idVec3 &about ) {
	const idMat3 axis = Axis();
	const float  units = UnitsPerPixel( about );
	origin += axis[1] * ( pixels.x * units ) + axis[2] * ( pixels.y * units );
}

void idEditorCamera::Look( kitVec_t pixels ) {
	SetAngles( idAngles( angles.pitch + pixels.y * LOOK_SPEED,
		angles.yaw - pixels.x * LOOK_SPEED, 0.0f ) );
}

void idEditorCamera::Orbit( kitVec_t pixels, const idVec3 &about ) {
	const idVec3 local = Local( about );
	Look( pixels * 2.0f );
	origin = about - local * Axis();
}

void idEditorCamera::Fly( const idVec3 &direction ) {
	const idMat3 axis = Axis();
	origin += axis[0] * direction.x + axis[1] * direction.y
		+ idVec3( 0, 0, 1 ) * direction.z;
}

/*
================
idEditorCamera::Dolly

What is below the mouse stays there
================
*/
void idEditorCamera::Dolly( float steps, kitVec_t pixel, float distance ) {
	constexpr float STEP = 0.85f;
	const float     part = powf( STEP, steps );

	if ( IsFlat() ) {
		const editorRay_t before = RayAt( pixel );
		SetZoom( zoom * part );
		origin += before.start - RayAt( pixel ).start;
		return;
	}
	origin += RayAt( pixel ).direction * ( distance * ( 1.0f - part ) );
}

void idEditorCamera::Frame( const idBounds &bounds ) {
	const idVec3 center = bounds.GetCenter();
	const float  radius = std::max( bounds.GetRadius( center ), 32.0f ) * 1.1f;

	if ( IsFlat() ) {
		SetZoom( 2.0f * radius / std::min( width, height ) );
		origin = center;
		return;
	}
	const float half = DEG2RAD( std::min( FovX(), FovY() ) ) * 0.5f;
	origin = center - Axis()[0] * ( radius / sinf( half ) );
}
