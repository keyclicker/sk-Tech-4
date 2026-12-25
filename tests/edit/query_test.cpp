// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditFiles.h"
#include "../../edit/EditMapChanges.h"
#include "../../edit/EditMapCheck.h"
#include "../../edit/EditMapQuery.h"
#include "../Test.h"
#include "MapCompare.h"

/*
==============================================================================

    Finding things in a map, and changes that are made of several

==============================================================================
*/

/*
================
TestMap

A room without walls: a light, two doors with one name, and a turned one with
a brush, 32 units wide, at 100 0 0
================
*/
static std::unique_ptr<idEditMap> TestMap() {
	auto map = idEditMap::New();

	CHECK(
		map->AddBrush( 0,
			   EditBrush_Box(
				   idBounds( idVec3( -64, -64, -16 ), idVec3( 64, 64, 0 ) ),
				   "textures/test/floor" ) )
			.has_value() );
	CHECK(
		map->CreateEntity(
			   "light", { { "name", "lamp" }, { "origin", "0 0 64" } } )
			.has_value() );
	CHECK(
		map->CreateEntity( "func_door",
			   { { "name", "door" }, { "target0", "lamp" },
				   { "lamp", "lamp" } } )
			.has_value() );
	CHECK(
		map->CreateEntity( "func_static",
			   { { "name", "turned" }, { "origin", "100 0 0" },
				   { "rotation", "0 1 0 -1 0 0 0 0 1" } } )
			.has_value() );
	return map;
}

static bool SameBounds( const idBounds &bounds, const idBounds &expected ) {
	return bounds.Compare( expected, 0.001f );
}

TEST( query, Entities ) {
	const auto map = TestMap();
	const auto find = [&]( const editEntityQuery_t &query ) {
		return EditMap_FindEntities( *map, query );
	};
	using list_t = std::vector<int>;

	CHECK( find( {} ) == list_t( { 0, 1, 2, 3 } ) );
	CHECK( find( { .className = "FUNC_*" } ) == list_t( { 2, 3 } ) );
	CHECK( find( { .className = "func" } ).empty() );
	CHECK( find( { .name = "?oor" } ) == list_t( { 2 } ) );
	CHECK( find( { .key = "ORIGIN" } ) == list_t( { 1, 3 } ) );
	CHECK( find( { .value = "lamp" } ) == list_t( { 1, 2 } ) );

	// the value has to be that of the key
	CHECK( find( { .key = "name", .value = "lamp" } ) == list_t( { 1 } ) );
	CHECK( find( { .className = "light", .key = "target0" } ).empty() );

	const idBounds box( idVec3( -1, -1, 0 ), idVec3( 1, 1, 100 ) );
	CHECK( find( { .className = "light", .box = box } ) == list_t( { 1 } ) );
	CHECK( find( { .box = box } ) == list_t( { 0, 1, 2 } ) );
}

TEST( query, Primitives ) {
	const auto map = TestMap();
	const auto brush = EditBrush_Box(
		idBounds( idVec3( 100, 0, 0 ), idVec3( 132, 8, 64 ) ), "textures/a" );

	CHECK_EQ( *EditMap_AddBrushInWorld( *map, 3, brush ), 0 );
	CHECK_EQ( map->NumPrimitives( 0 ), 1 );

	const auto find = [&]( const editPrimitiveQuery_t &query ) {
		return EditMap_FindPrimitives( *map, query );
	};
	using list_t = std::vector<editPrimitiveId_t>;

	CHECK( find( {} ) == list_t( { { 0, 0 }, { 3, 0 } } ) );
	CHECK( find( { .entity = 3 } ) == list_t( { { 3, 0 } } ) );
	CHECK( find( { .material = "*/floor" } ) == list_t( { { 0, 0 } } ) );

	const idBounds box( idVec3( 120, 4, 4 ), idVec3( 121, 5, 5 ) );
	CHECK( find( { .box = box } ) == list_t( { { 3, 0 } } ) );
}

TEST( query, References ) {
	const auto map = TestMap();
	const auto found = EditMap_FindReferences( *map, "LAMP" );

	// "lamp" "lamp" is no key that names an entity
	CHECK( found == std::vector<editMention_t>( { { 2, "target0" } } ) );
	CHECK( EditMap_FindReferences( *map, "" ).empty() );
}

/*
================
What is made at a place in the world is there, in an entity that is turned and
somewhere else, too
================
*/
TEST( query, InWorld ) {
	const auto     map = TestMap();
	const idBounds box( idVec3( 110, -8, 0 ), idVec3( 142, 8, 64 ) );

	const auto brush =
		EditMap_AddBrushInWorld( *map, 3, EditBrush_Box( box, "textures/a" ) );
	CHECK( SameBounds( EditMap_PrimitiveBounds( *map, 3, *brush ), box ) );

	editPatch_t patch = { .material = "textures/b", .width = 3, .height = 3 };
	for ( int i = 0; i < 9; i++ ) {
		patch.points.push_back(
			{ idVec3( 110.0f + 8.0f * ( i / 3 ), 4.0f * ( i % 3 ), 32.0f ),
				idVec2( 0.0f, 0.0f ) } );
	}
	const auto added = EditMap_AddPatchInWorld( *map, 3, patch );
	CHECK_EQ( *added, 1 );

	const editPatch_t read = *EditMap_PatchInWorld( *map, 3, *added );
	for ( size_t i = 0; i < patch.points.size(); i++ ) {
		CHECK( read.points[i].xyz.Compare( patch.points[i].xyz, 0.001f ) );
	}

	CHECK( SameBounds( EditMap_EntityBounds( *map, 3 ), box ) );
	CHECK( SameBounds(
		EditMap_EntityBounds( *map, 1 ), idBounds( idVec3( 0, 0, 64 ) ) ) );
	CHECK( EditMap_Check( *map ).empty() );
	CheckSameAsMapFile( *map );
}

TEST( query, SetKeys ) {
	const auto     map = TestMap();
	const idBounds box( idVec3( 0, 0, 0 ), idVec3( 8, 8, 8 ) );
	CHECK( EditMap_AddBrushInWorld( *map, 2, EditBrush_Box( box, "a" ) )
			.has_value() );

	// brushes stay where they are, the number keeps its spelling
	const auto done = EditMap_SetKeys(
		*map, 2, { { "origin", "4.10 4 4" }, { "health", "5" } } );
	CHECK( done && done->kept.empty() );
	CHECK( map->Value( 2, "origin" ) == "4.10 4 4" );
	CHECK( map->Value( 2, "health" ) == "5" );
	CHECK( SameBounds( EditMap_EntityBounds( *map, 2 ), box ) );

	// references follow, and what may be something else is told
	const auto renamed =
		EditMap_SetKeys( *map, 1, { { "name", "sun" }, { "a", "b" } } );
	CHECK_EQ( renamed->numReferences, 1 );
	CHECK( renamed->kept == std::vector<editMention_t>( { { 2, "lamp" } } ) );
	CHECK( map->Value( 2, "target0" ) == "sun" );

	for ( const char *origin : { "", "1 2", "1 2 x", "1 2 3 4", "1,2,3" } ) {
		CHECK_EQ(
			EditMap_SetKeys( *map, 2, { { "origin", origin } } ).error().code,
			EDIT_INVALID_PARAMETER );
	}

	const std::vector<std::string> gone = { "origin", "health" };
	CHECK( EditMap_RemoveKeys( *map, 2, gone ).has_value() );
	CHECK( !map->HasKey( 2, "origin" ) && !map->HasKey( 2, "health" ) );
	CHECK( SameBounds( EditMap_EntityBounds( *map, 2 ), box ) );
	CHECK_EQ(
		EditMap_RemoveKeys( *map, 2, gone ).error().code, EDIT_NOT_FOUND );
}

/*
==============================================================================

    New shapes

==============================================================================
*/

TEST( query, Hull ) {
	std::vector<idVec3> corners;
	corners.reserve( 9 );
	for ( int i = 0; i < 8; i++ ) {
		corners.emplace_back( i & 1 ? 64.0f : -64.0f, i & 2 ? 32.0f : 0.0f,
			i & 4 ? 4096.0f : -16.0f );
	}

	// the same as a box, a corner inside changes nothing
	corners.emplace_back( 0.0f, 16.0f, 0.0f );
	const editBrush_t box = EditBrush_Hull( corners, "a" );
	CHECK_EQ( box.sides.size(), 6 );
	CHECK( EditBrush_Check( box ).empty() );
	for ( const editSide_t &side : box.sides ) {
		CHECK_EQ( side.plane.Normal().LengthSqr(), 1.0f );
	}

	// a ramp and a pyramid
	const std::vector<idVec3> ramp = { idVec3( 0, 0, 0 ), idVec3( 64, 0, 0 ),
		idVec3( 0, 64, 0 ), idVec3( 64, 64, 0 ), idVec3( 64, 0, 32 ),
		idVec3( 64, 64, 32 ) };
	CHECK_EQ( EditBrush_Hull( ramp, "a" ).sides.size(), 5 );
	CHECK( EditBrush_Check( EditBrush_Hull( ramp, "a" ) ).empty() );

	const std::vector<idVec3> pyramid = { idVec3( 0, 0, 0 ), idVec3( 64, 0, 0 ),
		idVec3( 0, 64, 0 ), idVec3( 64, 64, 0 ), idVec3( 32, 32, 50 ) };
	CHECK_EQ( EditBrush_Hull( pyramid, "a" ).sides.size(), 5 );
	CHECK( EditBrush_Check( EditBrush_Hull( pyramid, "a" ) ).empty() );

	// nothing with a volume
	const std::span flat( ramp.data(), 4 );
	CHECK( !EditBrush_Check( EditBrush_Hull( flat, "a" ) ).empty() );
	CHECK( !EditBrush_Check( EditBrush_Hull( flat.first( 2 ), "a" ) ).empty() );
	CHECK( !EditBrush_Check( EditBrush_Hull( {}, "a" ) ).empty() );
}

TEST( query, NaturalTexture ) {
	editPatch_t patch = { .material = "a", .width = 3, .height = 3 };
	for ( int i = 0; i < 9; i++ ) {
		patch.points.push_back(
			{ idVec3( 64.0f * ( i / 3 ), 0.0f, 32.0f * ( i % 3 ) ),
				idVec2( 5.0f, 5.0f ) } );
	}
	EditPatch_SetNaturalTexture( patch );

	CHECK( patch.points[0].st == idVec2( 0.0f, 0.0f ) );
	CHECK( patch.points[2].st == idVec2( 0.0f, -1.0f ) );
	CHECK( patch.points[8].st == idVec2( 2.0f, -1.0f ) );
}

TEST( query, Matches ) {
	CHECK( EditFiles_Matches( "light_12", "LIGHT*" ) );
	CHECK( EditFiles_Matches( "a/b/c", "*b?c" ) );
	CHECK( EditFiles_Matches( "", "*" ) && EditFiles_Matches( "", "" ) );
	CHECK( !EditFiles_Matches( "lights", "light" ) );
}
