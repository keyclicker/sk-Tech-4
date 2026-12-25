// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../editor/EditorHandles.h"
#include "../Test.h"

/*
==============================================================================

    Handles, and what a drag means

    From above a pixel is a unit, x to the right and y up the screen.

==============================================================================
*/

static idEditorCamera FromAbove() {
	idEditorCamera camera( editorViewKind_t::TOP );
	camera.SetSize( 400.0f, 400.0f );
	return camera;
}

static const idBounds BOX( idVec3( -32, -16, 0 ), idVec3( 32, 16, 64 ) );
static const idVec3   MIDDLE( 0, 0, 32 );

static idEditorDrag Drag( editorGrip_t grip, kitVec_t start ) {
	return { grip, start, BOX, MIDDLE, BOX[0] };
}

TEST( handles, hit ) {
	const idEditorCamera camera = FromAbove();

	const idEditorHandles move( editorTool_t::MOVE, camera, BOX, MIDDLE, 1.0f );
	CHECK( move.Hit( { 260.0f, 200.0f } )
		== ( editorGrip_t{ editorGrip_t::LINE, 0 } ) );
	CHECK( move.Hit( { 200.0f, 140.0f } )
		== ( editorGrip_t{ editorGrip_t::LINE, 1 } ) );
	CHECK( move.Hit( { 226.0f, 174.0f } )
		== ( editorGrip_t{ editorGrip_t::PLANE, 2 } ) );
	CHECK( !move.Hit( { 330.0f, 330.0f } ) );

	const idEditorHandles turn(
		editorTool_t::ROTATE, camera, BOX, MIDDLE, 1.0f );
	CHECK( turn.Hit( { 200.0f + 84.0f, 200.0f } )
		== ( editorGrip_t{ editorGrip_t::RING, 2 } ) );

	// two for each axis that isn't along the view
	const idEditorHandles size(
		editorTool_t::SCALE, camera, BOX, MIDDLE, 1.0f );
	CHECK( size.Hit( { 232.0f, 200.0f } )
		== ( editorGrip_t{ editorGrip_t::FACE, 0, 1 } ) );
	CHECK( size.Hit( { 200.0f, 216.0f } )
		== ( editorGrip_t{ editorGrip_t::FACE, 1, -1 } ) );
}

TEST( handles, move ) {
	const idEditorCamera camera = FromAbove();
	const editorSnap_t   grid = { .grid = 8.0f };

	idEditorDrag drag = Drag( { editorGrip_t::PLANE, 2 }, { 200.0f, 200.0f } );
	CHECK( drag.To( camera, { 213.0f, 195.0f }, grid ).by
		== idVec3( 16.0f, 8.0f, 0.0f ) );
	CHECK( drag.To( camera, { 213.0f, 195.0f }, {} )
			.by.Compare( idVec3( 13.0f, 5.0f, 0.0f ), 0.01f ) );
	CHECK( drag.To( camera, { 203.0f, 198.0f }, grid ).IsNothing() );

	idEditorDrag along = Drag( { editorGrip_t::LINE, 1 }, { 200.0f, 200.0f } );
	CHECK( along.To( camera, { 260.0f, 168.0f }, grid ).by
		== idVec3( 0.0f, 32.0f, 0.0f ) );
	CHECK( along.ToNumber( -5.0f ).by == idVec3( 0.0f, -5.0f, 0.0f ) );
}

// what isn't on the grid comes to lie on it, where it was moved
TEST( handles, onto_grid ) {
	const idEditorCamera camera = FromAbove();
	idEditorDrag         drag( { editorGrip_t::PLANE, 2 }, { 200.0f, 200.0f },
				idBounds( idVec3( 3, 3, 3 ) ), vec3_origin, idVec3( 3, 3, 3 ) );

	CHECK( drag.To( camera, { 210.0f, 200.0f }, { .grid = 8.0f } ).by
		== idVec3( 13.0f, 0.0f, 0.0f ) );
}

// a slanted side goes along its normal, by steps of the grid on it
TEST( handles, along_a_normal ) {
	const float        half = idMath::SQRT_1OVER2;
	const editorGrip_t grip = { .type = editorGrip_t::NORMAL,
		.direction = idVec3( half, half, 0 ) };
	idEditorDrag       drag = Drag( grip, { 200.0f, 200.0f } );

	const editorMotion_t motion =
		drag.To( FromAbove(), { 220.0f, 200.0f }, { .grid = 8.0f } );
	CHECK_NEAR( motion.by * grip.direction, 16.0f, 0.01f );
	CHECK_NEAR( motion.by.x, motion.by.y, 0.001f );
	CHECK_NEAR( drag.ToNumber( -4.0f ).by * grip.direction, -4.0f, 0.001f );
}

TEST( handles, turn ) {
	const idEditorCamera camera = FromAbove();
	idEditorDrag drag = Drag( { editorGrip_t::RING, 2 }, { 280.0f, 200.0f } );

	// from x to y, seen from above
	CHECK_NEAR(
		drag.To( camera, { 200.0f, 120.0f }, {} ).degrees, 90.0f, 0.01f );
	CHECK_NEAR(
		drag.To( camera, { 120.0f, 200.0f }, {} ).degrees, 180.0f, 0.01f );
	drag.To( camera, { 200.0f, 280.0f }, {} );
	drag.To( camera, { 280.0f, 200.0f }, {} );
	CHECK_NEAR(
		drag.To( camera, { 200.0f, 120.0f }, {} ).degrees, 450.0f, 0.01f );

	drag = Drag( { editorGrip_t::RING, 2 }, { 280.0f, 200.0f } );
	CHECK_NEAR(
		drag.To( camera, { 270.0f, 170.0f }, { .degrees = 15.0f } ).degrees,
		30.0f, 0.01f );
}

TEST( handles, size ) {
	const idEditorCamera camera = FromAbove();
	const editorSnap_t   grid = { .grid = 8.0f };

	// the right side goes from 32 to 64, the left one stays
	idEditorDrag drag =
		Drag( { editorGrip_t::FACE, 0, 1 }, { 232.0f, 200.0f } );
	editorMotion_t motion = drag.To( camera, { 263.0f, 200.0f }, grid );
	CHECK( motion.factors.Compare( idVec3( 1.5f, 1.0f, 1.0f ), 0.001f ) );
	CHECK_NEAR( motion.about.x, -32.0f, 0.001f );

	// never through the other side
	motion = drag.To( camera, { 0.0f, 200.0f }, grid );
	CHECK_NEAR( motion.factors.x, 8.0f / 64.0f, 0.001f );

	motion = drag.ToNumber( 128.0f );
	CHECK_NEAR( motion.factors.x, 2.0f, 0.001f );

	// from the other side
	drag = Drag( { editorGrip_t::FACE, 0, -1 }, { 168.0f, 200.0f } );
	motion = drag.To( camera, { 136.0f, 200.0f }, grid );
	CHECK_NEAR( motion.factors.x, 1.5f, 0.001f );
	CHECK_NEAR( motion.about.x, 32.0f, 0.001f );

	drag = Drag( { editorGrip_t::WHOLE }, { 240.0f, 200.0f } );
	motion = drag.To( camera, { 280.0f, 200.0f }, grid );
	CHECK( motion.factors.Compare( idVec3( 2.0f, 2.0f, 2.0f ), 0.001f ) );
}
