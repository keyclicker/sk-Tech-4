// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../editor/EditorGeometry.h"
#include "../../editor/EditorLines.h"
#include "../../editor/EditorPicking.h"
#include "../Test.h"

/*
==============================================================================

    Shapes of a map, what an update finds, and what a ray hits

==============================================================================
*/

static std::unique_ptr<idEditMap> LoadRooms() {
	return idEditMap::Load( EDIT_TEST_DATA "/base/maps/rooms.map" ).value();
}

static idEditTransform Moved( float x, float y, float z ) {
	return idEditTransform::FromAxis( mat3_identity, idVec3( x, y, z ) );
}

// The front of a triangle is where the engine thinks it is. Curves have their
// own order of points, so both kinds are looked at
TEST( geometry, fronts ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;
	geometry.Update( map.get() );

	int numTriangles[2] = {};
	int numWrong = 0;
	for ( const editorEntity_t &entity : geometry.Entities() ) {
		for ( const editorShapePtr_t &shape : entity.shapes ) {
			for ( const editorSurface_t &surface : shape->surfaces ) {
				const auto &indexes = surface.indexes;
				for ( size_t i = 0; i < indexes.size(); i += 3 ) {
					const editorVertex_t &a = surface.vertexes[indexes[i]];
					const editorVertex_t &b = surface.vertexes[indexes[i + 1]];
					const editorVertex_t &c = surface.vertexes[indexes[i + 2]];

					idPlane plane;
					if ( !plane.FromPoints( a.xyz, b.xyz, c.xyz ) ) {
						continue;
					}
					numTriangles[shape->isPatch]++;
					numWrong += plane.Normal() * a.normal <= 0.0f;
				}
			}
		}
	}
	CHECK( numTriangles[0] > 100 );
	CHECK( numTriangles[1] > 10 );
	CHECK_EQ( numWrong, 0 );
}

TEST( geometry, edges_of_a_box ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;
	geometry.Update( map.get() );

	const editorShape_t &floor = geometry.Shape( { 0, 0 } );
	CHECK_EQ( floor.surfaces.size(), 6 );
	CHECK_EQ( floor.edges.size(), 24 );
	CHECK( floor.bounds.Compare(
		idBounds( idVec3( -256, -128, -16 ), idVec3( 272, 128, 0 ) ), 0.01f ) );
}

TEST( geometry, only_what_has_changed ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;

	const editorChanges_t first = geometry.Update( map.get() );
	CHECK_EQ( first.changed.size(), map->NumEntities() );
	CHECK( geometry.Update( map.get() ).IsEmpty() );

	const editorShapePtr_t floor = geometry.Entities()[0].shapes[0];
	const editorShapePtr_t wall = geometry.Entities()[0].shapes[2];
	CHECK( map->TransformPrimitives( 0, std::array{ 2 }, Moved( 8, 0, 0 ) )
			.has_value() );

	const editorChanges_t second = geometry.Update( map.get() );
	CHECK_EQ( second.changed.size(), 1 );
	CHECK_EQ( second.changed[0], map->IdOf( 0 ) );
	CHECK( second.renumbered.empty() );
	CHECK( geometry.Entities()[0].shapes[0] == floor );
	CHECK( geometry.Entities()[0].shapes[2] != wall );
}

TEST( geometry, brushes_get_other_numbers ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;
	geometry.Update( map.get() );

	CHECK( map->RemovePrimitives( 0, std::array{ 3, 4 } ).has_value() );
	const editorChanges_t changes = geometry.Update( map.get() );

	CHECK_EQ( changes.renumbered.size(), 1 );
	const std::vector<int> &numbers = changes.renumbered[0].numbers;
	CHECK_EQ( numbers[2], 2 );
	CHECK_EQ( numbers[3], -1 );
	CHECK_EQ( numbers[4], -1 );
	CHECK_EQ( numbers[5], 3 );

	// one is changed and one is new, as after a cut
	editBrush_t brush = *map->Brush( 0, 1 );
	brush.sides[0].material = "textures/other";
	CHECK( map->SetBrush( 0, 1, brush ).has_value() );
	CHECK( map->AddBrush( 0, brush ).has_value() );
	const editorChanges_t cut = geometry.Update( map.get() );
	for ( int i = 0; const int number : cut.renumbered[0].numbers ) {
		CHECK_EQ( number, i++ );
	}
}

TEST( geometry, entities_keep_their_id ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;
	geometry.Update( map.get() );

	const int light = map->Find( "light_1" ).at( 0 );
	const int id = map->IdOf( light );
	const int last = map->IdOf( map->NumEntities() - 1 );
	CHECK_EQ( geometry.IndexOf( id ), light );

	CHECK( map->DeleteEntities( std::array{ light } ).has_value() );
	const editorChanges_t changes = geometry.Update( map.get() );

	CHECK( changes.changed.empty() );
	CHECK_EQ( changes.removed.size(), 1 );
	CHECK_EQ( geometry.IndexOf( id ), -1 );
	CHECK_EQ( geometry.IndexOf( last ), map->NumEntities() - 1 );
}

TEST( picking, nearest_first ) {
	const auto       map = LoadRooms();
	idEditorGeometry geometry;
	geometry.Update( map.get() );

	// from the middle of the left room down, and out through the floor
	const editorRay_t ray = { idVec3( -200, 100, 64 ), idVec3( 0, 0, -1 ) };
	const auto        all =
		EditorPicking_Hits( geometry, ray, []( int ) { return true; } );

	CHECK( !all.empty() );
	CHECK( all[0].place == ( editorPlace_t{ 0, 0 } ) );
	CHECK_EQ( all[0].surface, 1 ); // the side that looks up
	CHECK_NEAR( all[0].distance, 64.0f, 0.01f );
	for ( size_t i = 1; i < all.size(); i++ ) {
		CHECK( all[i - 1].distance <= all[i].distance );
	}

	CHECK( EditorPicking_Hits( geometry, ray, []( int ) {
		return false;
	} ).empty() );
}

TEST( picking, boxes ) {
	const idBounds box( idVec3( -8, -8, -8 ), idVec3( 8, 8, 8 ) );
	const idVec3   origin( 100, 0, 0 );
	const idMat3   turned = idAngles( 0, 45, 0 ).ToMat3();
	const auto     hit = [&]( const idVec3 &start, const idVec3 &direction ) {
        return EditorPicking_HitBox(
            box, origin, turned, { start, direction } );
	};

	// a corner comes first
	CHECK_NEAR( hit( vec3_origin, idVec3( 1, 0, 0 ) ).value_or( -1.0f ),
		100.0f - 8.0f * idMath::SQRT_TWO, 0.01f );
	CHECK( !hit( vec3_origin, idVec3( -1, 0, 0 ) ) );
	CHECK( !hit( vec3_origin, idVec3( 0, 1, 0 ) ) );
	CHECK_NEAR(
		hit( origin, idVec3( 0, 1, 0 ) ).value_or( -1.0f ), 0.0f, 0.01f );
}

TEST( lines, box ) {
	idEditorLines lines;
	lines.Box( idBounds( vec3_origin, idVec3( 2, 4, 8 ) ), idVec3( 10, 0, 0 ),
		mat3_identity, { 255, 255, 255, 255 } );

	CHECK_EQ( lines.Lines().size(), 12 );
	idBounds all;
	all.Clear();
	for ( const editorLine_t &line : lines.Lines() ) {
		all.AddPoint( line.from );
		all.AddPoint( line.to );
	}
	CHECK( all.Compare(
		idBounds( idVec3( 10, 0, 0 ), idVec3( 12, 4, 8 ) ), 0.001f ) );
}
