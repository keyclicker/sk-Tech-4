// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../editor/EditorPicking.h"
#include "../../editor/EditorSelection.h"
#include "../Test.h"

/*
==============================================================================

    What is selected, and what the mouse is at in pixels

==============================================================================
*/

constexpr int WORLD = 1;

TEST( selection, order ) {
	idEditorSelection selection;
	const int         revision = selection.Revision();

	selection.Add( std::array{ editorItem_t{ 7 }, editorItem_t{ 5 },
		editorItem_t{ WORLD, 9 }, editorItem_t{ WORLD, 2 },
		editorItem_t{ 7 } } );
	CHECK_EQ( selection.Num(), 4 );
	CHECK( selection.Active() == ( editorItem_t{ WORLD, 2 } ) );
	CHECK( selection.Entities() == ( std::vector{ 7, 5 } ) );
	CHECK( selection.Primitives() == ( std::vector{ 2, 9 } ) );
	CHECK( selection.Revision() != revision );

	selection.Toggle( { WORLD, 2 } );
	selection.Toggle( { 8 } );
	CHECK( selection.Active() == editorItem_t{ 8 } );
	CHECK( !selection.Contains( { WORLD, 2 } ) );

	// the same again is no change
	const int                       now = selection.Revision();
	const std::vector<editorItem_t> same = selection.Items();
	selection.Set( same );
	CHECK_EQ( selection.Revision(), now );
}

// brushes that come and go in front of a selected one move its index
TEST( selection, follows ) {
	idEditorSelection selection;
	selection.Add(
		std::array{ editorItem_t{ WORLD, 1 }, editorItem_t{ WORLD, 4 },
			editorItem_t{ WORLD, 8 }, editorItem_t{ 5 }, editorItem_t{ 6 } } );

	selection.Follow( { .changed = { WORLD },
		.removed = { 6 },
		.renumbered = { { WORLD, { 0, 1, 2, -1, -1, 3, 4, 5, 6 } } } } );
	CHECK( selection.Items()
		== ( std::vector{ editorItem_t{ WORLD, 1 }, editorItem_t{ WORLD, 6 },
			editorItem_t{ 5 } } ) );

	selection.Follow( { .changed = { WORLD },
		.removed = {},
		.renumbered = { { WORLD, { 3, 4, 5, 6, 7, 8, 9 } } } } );
	CHECK( selection.Primitives() == ( std::vector{ 4, 9 } ) );
}

// their brushes move like any other, and nothing else is selected with them
TEST( selection, faces ) {
	idEditorSelection  selection;
	const editorItem_t side = { WORLD, 4, 2 };

	selection.Add( std::array{ editorItem_t{ WORLD, 1 }, editorItem_t{ 5 } } );
	CHECK( !selection.HasFaces() );
	selection.Add( std::array{ side, editorItem_t{ 5, 0, 1 } } );
	CHECK( selection.HasFaces() );
	CHECK_EQ( selection.Items().size(), size_t( 2 ) );

	// both belong to an entity, and neither is one
	CHECK( selection.Primitives().empty() );
	CHECK( selection.Entities().empty() );

	selection.Follow( { .changed = { WORLD },
		.removed = {},
		.renumbered = { { WORLD, { -1, 0, 1, 2, 3 } } } } );
	CHECK( selection.Contains( editorItem_t{ WORLD, 3, 2 } ) );
	CHECK( selection.Contains( editorItem_t{ 5, 0, 1 } ) );

	selection.Toggle( { 6 } );
	CHECK( !selection.HasFaces() );
	CHECK_EQ( selection.Items().size(), size_t( 1 ) );
}

static idEditorCamera Top() {
	idEditorCamera camera( editorViewKind_t::TOP );
	camera.SetSize( 200.0f, 200.0f );
	return camera; // a unit is a pixel, the middle is 0 0
}

TEST( picking, lines ) {
	const idEditorCamera camera = Top();
	const auto distance = [&]( const idVec3 &from, const idVec3 &to ) {
		return EditorPicking_LineDistance( camera, from, to, { 100.0f, 90.0f } )
			.value_or( -1.0f );
	};
	CHECK_NEAR(
		distance( idVec3( -50, 0, 0 ), idVec3( 50, 0, 64 ) ), 10.0f, 0.01f );
	CHECK_NEAR(
		distance( idVec3( 3, 14, 0 ), idVec3( 50, 14, 0 ) ), 5.0f, 0.01f );

	// one that goes through the camera to its back
	idEditorCamera flying( editorViewKind_t::CAMERA );
	flying.SetSize( 200.0f, 200.0f );
	const auto half = EditorPicking_LineDistance( flying, idVec3( 100, 0, -10 ),
		idVec3( -100, 0, -10 ), { 100.0f, 200.0f } );
	CHECK( half && *half < 1.0f );
	CHECK( !EditorPicking_LineDistance( flying, idVec3( -10, 0, 0 ),
		idVec3( -100, 0, 0 ), { 100.0f, 100.0f } ) );
}

TEST( picking, rects ) {
	const auto rect = EditorPicking_RectOf( Top(),
		idBounds( idVec3( -4, -2, 0 ), idVec3( 4, 2, 100 ) ),
		idVec3( 10, 20, 0 ), idAngles( 0, 90, 0 ).ToMat3() );
	CHECK( rect.has_value() );
	CHECK_NEAR( rect->x, 108.0f, 0.01f );
	CHECK_NEAR( rect->y, 76.0f, 0.01f );
	CHECK_NEAR( rect->w, 4.0f, 0.01f );
	CHECK_NEAR( rect->h, 8.0f, 0.01f );
}
