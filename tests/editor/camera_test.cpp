// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../editor/EditorCamera.h"
#include "../Test.h"

/*
==============================================================================

    Cameras: pixels to rays and back, and how they move

==============================================================================
*/

static idEditorCamera MakeCamera( editorViewKind_t kind ) {
	idEditorCamera camera( kind );
	camera.SetSize( 800.0f, 600.0f );
	camera.SetOrigin( idVec3( 100.0f, -50.0f, 64.0f ) );
	if ( !camera.IsFlat() ) {
		camera.SetAngles( idAngles( 20.0f, 65.0f, 0.0f ) );
	}
	return camera;
}

static void CheckPixel( const kitVec_t &actual, const kitVec_t &expected ) {
	CHECK_NEAR( actual.x, expected.x, 0.05f );
	CHECK_NEAR( actual.y, expected.y, 0.05f );
}

TEST( camera, pixels_are_rays ) {
	for ( int kind = 0; kind < static_cast<int>( editorViewKind_t::COUNT );
		kind++ ) {
		const idEditorCamera camera =
			MakeCamera( static_cast<editorViewKind_t>( kind ) );

		for ( const kitVec_t pixel : { kitVec_t{ 0.0f, 0.0f },
				  { 400.0f, 300.0f }, { 790.0f, 20.0f } } ) {
			const auto back =
				camera.Project( camera.RayAt( pixel ).At( 200.0f ) );
			CHECK( back.has_value() );
			CheckPixel( back.value_or( kitVec_t{} ), pixel );
		}
	}
}

// the matrix of the GPU and the arithmetic for the mouse are the same
TEST( camera, matrix_projects ) {
	for ( int kind = 0; kind < static_cast<int>( editorViewKind_t::COUNT );
		kind++ ) {
		const idEditorCamera camera =
			MakeCamera( static_cast<editorViewKind_t>( kind ) );
		const idVec3 point = camera.RayAt( { 600.0f, 100.0f } ).At( 300.0f );
		const std::array<idVec4, 4> rows = camera.Matrix();

		float clip[4];
		for ( int i = 0; i < 4; i++ ) {
			clip[i] = rows[i] * idVec4( point.x, point.y, point.z, 1.0f );
		}
		CheckPixel( { ( clip[0] / clip[3] + 1.0f ) * 400.0f,
						( 1.0f - clip[1] / clip[3] ) * 300.0f },
			{ 600.0f, 100.0f } );
	}
}

TEST( camera, nothing_behind_it ) {
	const idEditorCamera camera = MakeCamera( editorViewKind_t::CAMERA );
	CHECK( !camera.Project( camera.Origin() - camera.Axis()[0] * 10.0f ) );
}

TEST( camera, top_has_north_up ) {
	const idEditorCamera camera = MakeCamera( editorViewKind_t::TOP );
	const kitVec_t       middle = *camera.Project( camera.Origin() );
	const kitVec_t       north =
		*camera.Project( camera.Origin() + idVec3( 0, 10, 0 ) );
	const kitVec_t east =
		*camera.Project( camera.Origin() + idVec3( 10, 0, 0 ) );

	CheckPixel( north - middle, { 0.0f, -10.0f / camera.Zoom() } );
	CheckPixel( east - middle, { 10.0f / camera.Zoom(), 0.0f } );
}

TEST( camera, pan_follows_the_mouse ) {
	for ( int kind = 0; kind < static_cast<int>( editorViewKind_t::COUNT );
		kind++ ) {
		idEditorCamera camera =
			MakeCamera( static_cast<editorViewKind_t>( kind ) );
		const idVec3 held = camera.RayAt( { 300.0f, 200.0f } ).At( 256.0f );

		camera.Pan( { 50.0f, 30.0f }, held );
		CheckPixel( camera.Project( held ).value_or( kitVec_t{} ),
			{ 350.0f, 230.0f } );
	}
}

TEST( camera, wheel_keeps_what_is_under_the_mouse ) {
	idEditorCamera camera = MakeCamera( editorViewKind_t::TOP );
	const kitVec_t pixel = { 650.0f, 120.0f };
	const idVec3   under = camera.RayAt( pixel ).start;

	camera.Dolly( 3.0f, pixel, 0.0f );
	CHECK( camera.Zoom() < 1.0f );
	CheckPixel( *camera.Project( under ), pixel );
}

TEST( camera, orbit_keeps_the_distance ) {
	idEditorCamera camera = MakeCamera( editorViewKind_t::CAMERA );
	const idVec3   about = camera.RayAt( { 400.0f, 300.0f } ).At( 128.0f );

	camera.Orbit( { 120.0f, -40.0f }, about );
	CHECK_NEAR( ( camera.Origin() - about ).Length(), 128.0f, 0.05f );
	CheckPixel(
		camera.Project( about ).value_or( kitVec_t{} ), { 400.0f, 300.0f } );
}

TEST( camera, frame_shows_all_of_it ) {
	const idBounds box( idVec3( 500, 500, 0 ), idVec3( 900, 700, 200 ) );

	for ( int kind = 0; kind < static_cast<int>( editorViewKind_t::COUNT );
		kind++ ) {
		idEditorCamera camera =
			MakeCamera( static_cast<editorViewKind_t>( kind ) );
		camera.Frame( box );

		for ( int i = 0; i < 8; i++ ) {
			const auto pixel = camera.Project( idVec3( box[i & 1].x,
				box[( i >> 1 ) & 1].y, box[( i >> 2 ) & 1].z ) );
			CHECK( pixel && pixel->x >= 0.0f && pixel->x <= 800.0f
				&& pixel->y >= 0.0f && pixel->y <= 600.0f );
		}
	}
}

TEST( camera, ray_hits_a_plane ) {
	const editorRay_t ray = { idVec3( 0, 0, 10 ), idVec3( 0, 0, -1 ) };

	CHECK_NEAR( ray.Hit( idPlane( 0, 0, 1, 0 ) ).value_or( -1.0f ), 10.0f,
		0.001f );
	CHECK( !ray.Hit( idPlane( 0, 0, 1, -20 ) ) );  // behind
	CHECK( !ray.Hit( idPlane( 1, 0, 0, -20 ) ) );  // alongside
}
