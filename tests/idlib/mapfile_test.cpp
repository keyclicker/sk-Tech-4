#include "../../idlib/precompiled.h"

#include "../Test.h"

/*
==============================================================================

    Map files

==============================================================================
*/

// a wedge, a patch and a light, and all that the format allows around them
static const char mapText[] =
	"Version 2\n"
	"// entity 0\n"
	"{\n"
	"\"classname\" \"worldspawn\"\n"
	"\"message\" \"a \\ b  \"\n"
	"// primitive 0\n"
	"{\n"
	" brushDef3\n"
	" {\n"
	"  \"key\" \"value\"\n"
	"  ( 0 0 -1 0 ) ( ( 0.125 0 -4 ) ( 0 0.125 0.333333 ) ) "
	"\"textures/test/floor\" 0 0 0\n"
	"  ( 0 -1 0 0 ) ( ( 0.0625 0 0 ) ( 0 0.0625 0 ) ) "
	"\"textures/test/wall\" 0 0 0\n"
	"  ( 0 1 0 -64 ) ( ( 0.0625 0 0 ) ( 0 0.0625 0 ) ) "
	"\"textures/test/wall\"\n"
	"  ( -1 0 0 0 ) ( ( 0.0625 0 0 ) ( 0 0.0625 0 ) ) "
	"\"textures/test/wall\" 0 0 0\n"
	"  ( 0.707107 0 0.707107 -45.254834 ) "
	"( ( 0.0625 0 0 ) ( 0 0.0625 0 ) ) \"textures/test/wall\" 0 0 0\n"
	" }\n"
	"}\n"
	"}\n"
	"// entity 1\n"
	"{\n"
	"\"classname\" \"func_static\"\n"
	"\"name\" \"patch_1\"\n"
	"\"origin\" \"8 16 -32.5\"\n"
	"{\n"
	" patchDef3\n"
	" {\n"
	"  \"textures/test/pipe\"\n"
	"  ( 3 3 4 2 0 0 0 )\n"
	"  (\n"
	"  ( ( 0 0 0 0 0 ) ( 0 8 0 0 0.5 ) ( 0 16 0 0 1 ) )\n"
	"  ( ( 8 0 4 0.5 0 ) ( 8 8 4 0.5 0.5 ) ( 8 16 4 0.5 1 ) )\n"
	"  ( ( 16 0 0 1 0 ) ( 16 8 0 1 0.5 ) ( 16 16 0 1 1.1 ) )\n"
	"  )\n"
	" }\n"
	"}\n"
	"}\n"
	"{\n"
	"\"classname\" \"light\"\n"
	"\"name\" \"light_1\"\n"
	"\"origin\" \"1 2 3\"\n"
	"}\n";

TEST( mapfile, Parse ) {
	idMapFile map;

	Test_WriteFile( "maps/test.map", mapText );
	CHECK( !map.Parse( "maps/missing.map" ) );
	CHECK( map.Parse( "maps/test.map" ) );
	CHECK( map.HasPrimitiveData() );
	CHECK_EQ( map.GetName(), "maps/test" );
	CHECK_EQ( map.GetNumEntities(), 3 );
	if ( map.GetNumEntities() != 3 ) {
		return;
	}

	// a backslash in a value is a backslash, spaces at the end go
	const idMapEntity *world = map.GetEntity( 0 );
	CHECK_EQ( world->epairs.GetString( "message" ), "a \\ b" );
	CHECK_EQ( world->GetNumPrimitives(), 1 );
	CHECK_EQ( world->GetPrimitive( 0 )->GetType(), idMapPrimitive::TYPE_BRUSH );

	const auto *brush = static_cast<idMapBrush *>( world->GetPrimitive( 0 ) );
	CHECK_EQ( brush->epairs.GetString( "key" ), "value" );
	CHECK_EQ( brush->GetNumSides(), 5 );
	CHECK( brush->GetSide( 2 )->GetPlane()
		== idPlane( 0.0f, 1.0f, 0.0f, -64.0f ) );

	idVec4 texture[2];
	brush->GetSide( 0 )->GetTextureVectors( texture );
	CHECK( texture[0].Compare( idVec4( 0.0f, 0.125f, 0.0f, -4.0f ), 1e-5f ) );
	CHECK(
		texture[1].Compare( idVec4( -0.125f, 0.0f, 0.0f, 0.333333f ), 1e-5f ) );

	// points of a patch are relative to the origin of the entity
	const auto *patch =
		static_cast<idMapPatch *>( map.GetEntity( 1 )->GetPrimitive( 0 ) );
	CHECK_EQ( patch->GetWidth(), 3 );
	CHECK_EQ( patch->GetHorzSubdivisions(), 4 );
	CHECK_EQ( patch->GetVertSubdivisions(), 2 );
	CHECK( patch->GetExplicitlySubdivided() );
	CHECK( ( *patch )[1].xyz == idVec3( 0.0f, -16.0f, 36.5f ) );
	CHECK( ( *patch )[3].xyz == idVec3( -8.0f, -8.0f, 32.5f ) );

	CHECK( map.FindEntity( "LIGHT_1" ) == map.GetEntity( 2 ) );
	CHECK( map.FindEntity( "none" ) == nullptr );
}

// the .proc, .cm and .aas files of a map are thrown away if this differs
TEST( mapfile, GeometryCRC ) {
	idMapFile map;

	Test_WriteFile( "maps/test.map", mapText );
	CHECK( map.Parse( "maps/test" ) );
	CHECK_EQ( map.GetGeometryCRC(), 0x42270546 );
	CHECK_EQ( map.GetEntity( 0 )->GetGeometryCRC(), 0x80b505f0 );

	// entities that only have keys do not count
	map.RemoveEntities( "light" );
	CHECK_EQ( map.GetNumEntities(), 2 );
	map.RemoveEntity( map.GetEntity( 1 ) );
	CHECK_EQ( map.GetNumEntities(), 1 );
}

TEST( mapfile, WriteAndReparse ) {
	idMapFile map, again;

	Test_WriteFile( "maps/test.map", mapText );
	CHECK( map.Parse( "maps/test.map" ) );
	CHECK( map.Write( "maps/written", ".map" ) );

	const idStr       written = Test_ReadFile( "maps/written.map" );
	static const char start[] =
		"Version 2\n"
		"// entity 0\n"
		"{\n"
		"\"classname\" \"worldspawn\"\n"
		"\"message\" \"a \\ b\"\n"
		"// primitive 0\n"
		"{\n"
		" brushDef3\n"
		" {\n"
		"  \"key\" \"value\"\n"
		"  ( 0 0 -1 0 ) ( ( 0.125 0 -4 ) ( 0 0.125 0.3333329856 ) ) "
		"\"textures/test/floor\" 0 0 0\n";
	CHECK_EQ( written.Left( strlen( start ) ), start );
	CHECK(
		written.Find( "  \"textures/test/pipe\"\n"
					  "  ( 3 3 4 2 0 0 0 )\n"
					  "  (\n"
					  "   (  ( 0 0 0 0 0 ) ( 0 8 0 0 0.5 ) ( 0 16 0 0 1 ) )\n" )
		> 0 );

	// what is written reads back the same, bit for bit
	CHECK( again.Parse( "maps/written.map" ) );
	CHECK_EQ( again.GetGeometryCRC(), map.GetGeometryCRC() );
	CHECK( again.Write( "maps/written2", ".map" ) );
	CHECK_EQ( Test_ReadFile( "maps/written2.map" ), written );

	idTestDigest digest;
	digest.Add( written.c_str() );
	CHECK_EQ( digest.Get(), 0xf9c23bd6 );
}

// a .reg file with a part of the map goes first, the editor made them
TEST( mapfile, Region ) {
	idMapFile map;

	Test_WriteFile( "maps/part.map", mapText );
	Test_WriteFile(
		"maps/part.reg", "Version 2\n{\n\"classname\" \"worldspawn\"\n}\n" );
	CHECK( map.Parse( "maps/part.map" ) );
	CHECK_EQ( map.GetNumEntities(), 1 );
	CHECK( map.IsRegion() );
	CHECK( map.Parse( "maps/part.map", true ) );
	CHECK( !map.IsRegion() );
	CHECK_EQ( map.GetNumEntities(), 3 );
}

TEST( mapfile, NeedsReload ) {
	idMapFile map;

	CHECK( map.NeedsReload() );
	Test_WriteFile( "maps/reload.map", mapText );
	CHECK( map.Parse( "maps/reload" ) );
	CHECK( !map.NeedsReload() );
}

// keys of the world change the map while it loads
TEST( mapfile, WorldKeys ) {
	idMapFile map;
	idStr     text = mapText;

	text.Replace( "\"message\" \"a \\ b  \"",
		"\"removeEntities\" \"light\"\n"
		"\"overrideMaterial\" \"textures/test/all\"\n"
		"\"forceEntityNames\" \"1\"\n"
		"\"moveFuncGroups\" \"1\"" );
	text.Replace( "\"name\" \"patch_1\"\n", "" );
	text.Replace( "func_static", "func_group" );
	Test_WriteFile( "maps/keys.map", text );

	CHECK( map.Parse( "maps/keys.map" ) );
	CHECK_EQ( map.GetNumEntities(), 2 );
	CHECK_EQ( map.GetEntity( 0 )->GetNumPrimitives(), 2 );
	CHECK_EQ( map.GetEntity( 1 )->GetNumPrimitives(), 0 );
	CHECK_EQ( map.GetEntity( 1 )->epairs.GetString( "name" ), "func_group1" );

	const auto *patch =
		static_cast<idMapPatch *>( map.GetEntity( 0 )->GetPrimitive( 1 ) );
	CHECK_EQ( patch->GetMaterial(), "textures/test/all" );
}

// before version 2: three points for a plane, materials without textures/
TEST( mapfile, OldFormats ) {
	idMapFile map;

	Test_WriteFile( "maps/old.map",
		"{\n\"classname\" \"worldspawn\"\n"
		"{\nbrushDef\n{\n"
		"( 0 0 8 ) ( 0 1 8 ) ( 1 0 8 ) ( ( 1 0 0 ) ( 0 1 0 ) ) test/a 0 0 0\n"
		"}\n}\n"
		"{\n( 0 0 8 ) ( 0 1 8 ) ( 1 0 8 ) test/b 0 0 0 0.5 0.5 0 0 0\n}\n"
		"}\n" );
	CHECK( map.Parse( "maps/old.map" ) );
	CHECK_EQ( map.GetEntity( 0 )->GetNumPrimitives(), 2 );
	if ( map.GetEntity( 0 )->GetNumPrimitives() != 2 ) {
		return;
	}

	const auto *brush =
		static_cast<idMapBrush *>( map.GetEntity( 0 )->GetPrimitive( 0 ) );
	CHECK_EQ( brush->GetSide( 0 )->GetMaterial(), "textures/test/a" );
	CHECK(
		brush->GetSide( 0 )->GetPlane() == idPlane( 0.0f, 0.0f, 1.0f, -8.0f ) );

	const auto *quake =
		static_cast<idMapBrush *>( map.GetEntity( 0 )->GetPrimitive( 1 ) );
	CHECK( quake->GetSide( 0 )->GetPlane() == brush->GetSide( 0 )->GetPlane() );
}
