#include "../../idlib/precompiled.h"

#include "../../framework/DemoFile.h"
#include "../../renderer/tr_local.h"

#include "Golden.h"

/*
==============================================================================

    What the renderer draws the world with. Damaged content is an error or
    the default material, not a crash

==============================================================================
*/

// two areas with a triangle each, a portal and a node between them
static const char *const WORLD = R"(mapProcFile003

model { "_area0" 1
	{ "textures/test/wall" 3 3
	( -8 0 0 0 0 0 0 1 ) ( -4 0 0 1 0 0 0 1 ) ( -8 8 0 0 1 0 0 1 )
	0 1 2
	}
}

model { "_area1" 1
	{ "textures/test/wall" 3 3
	( 4 0 0 0 0 0 0 1 ) ( 8 0 0 1 0 0 0 1 ) ( 4 8 0 0 1 0 0 1 )
	0 1 2
	}
}

shadowModel { "_prelight_test"
	3 0 0 3 63
	( 0 0 0 ) ( 1 0 0 ) ( 0 1 0 )
	0 1 2
}

interAreaPortals { 2 1
	4 0 1 ( 0 -8 -8 ) ( 0 8 -8 ) ( 0 8 8 ) ( 0 -8 8 )
}

nodes { 1
	( 1 0 0 0 ) -2 -1
}
)";

/*
================
LoadWorld

  false if the engine said it is an error
================
*/
static bool LoadWorld( idRenderWorld *world, const idStr &text ) {
	// a name of its own, or the world is the one that is already there
	static int  number = 0;
	const idStr name = va( "maps/test_world%d", number++ );

	fileSystem->WriteFile( name + ".proc", text.c_str(), text.Length() );

	idGolden::WaitAfterError();

	try {
		return world->InitFromMap( name );
	} catch ( const idException & ) {
		return false;
	}
}

TEST( world, damaged_proc ) {
	struct damage_t {
		const char *what, *replacement;
	};

	static constexpr damage_t DAMAGES[] = {
		{ "mapProcFile003", "mapProcFile001" },
		{ "\"_area0\" 1", "\"_area0\" -1" },
		{ "wall\" 3 3", "wall\" -3 3" },
		{ "wall\" 3 3", "wall\" 2000000000 3" },
		{ "wall\" 3 3", "wall\" 3 -3" },
		{ "wall\" 3 3", "wall\" 3 2" },
		{ "0 1 2\n	}", "0 1 3\n	}" },
		{ "0 1 2\n	}", "0 -1 2\n	}" },
		{ "3 0 0 3 63", "-3 0 0 3 63" },
		{ "3 0 0 3 63", "3 6 0 3 63" },
		{ "3 0 0 3 63", "2 0 0 3 63" },
		{ "{ 2 1", "{ -2 1" },
		{ "{ 2 1", "{ 2 -1" },
		{ "4 0 1", "4 0 2" },
		{ "4 0 1", "4 -1 1" },
		{ "4 0 1", "-4 0 1" },
		{ "4 0 1", "4000 0 1" },
		{ "nodes { 1", "nodes { -1" },
		{ "-2 -1", "-2 -3" },
		{ "-2 -1", "-2 1" },
		{ "nodes", "interAreaPortals { 0 0 } nodes" },
		{ "nodes", "nodes { 0 } knots" },
	};

	idRenderWorld *world = renderSystem->AllocRenderWorld();

	const idStr good = WORLD;
	CHECK( LoadWorld( world, good ) );
	CHECK_EQ( world->NumAreas(), 2 );
	CHECK_EQ( world->NumPortals(), 1 );
	CHECK_EQ( world->PointInArea( idVec3( -4, 0, 0 ) ), 0 );
	CHECK_EQ( world->PointInArea( idVec3( 4, 0, 0 ) ), 1 );
	CHECK( world->AreasAreConnected( 0, 1, PS_BLOCK_VIEW ) );

	for ( const damage_t &damage : DAMAGES ) {
		idStr bad = good;

		CHECK( bad.Find( damage.what ) >= 0 );
		bad.Replace( damage.what, damage.replacement );
		CHECK( !LoadWorld( world, bad ) );
	}

	// without nodes everything is in the first area
	idStr flat = good;
	flat.CapLength( flat.Find( "nodes" ) );
	CHECK( LoadWorld( world, flat ) );
	CHECK_EQ( world->PointInArea( idVec3( 4, 0, 0 ) ), 0 );

	// what comes after an error still works
	CHECK( LoadWorld( world, good ) );
	CHECK_EQ( world->PointInArea( idVec3( 4, 0, 0 ) ), 1 );

	renderSystem->FreeRenderWorld( world );
}

// parse a material that is in no file
static const idMaterial *ParseMaterial( const char *name, const char *text ) {
	idDecl *decl = declManager->CreateNewDecl(
		DECL_MATERIAL, name, "materials/test_world.mtr" );

	decl->SetText( va( "%s %s", name, text ) );
	decl->Invalidate();

	return declManager->FindMaterial( name );
}

TEST( world, damaged_material ) {
	// the stages before the error have videos and programs to free
	const idMaterial *broken = ParseMaterial( "test/broken_stage",
		"{\n"
		"{ videomap video/none.roq\n videomap video/none.roq\n }\n"
		"{ videomap video/none.roq\n nonsense }\n"
		"}\n" );
	CHECK( broken->GetState() == DS_DEFAULTED );

	idStr stages = "{\n";
	for ( int i = 0; i <= MAX_SHADER_STAGES; i++ ) {
		stages += "{ map _white }\n";
	}
	stages += "}\n";

	const idMaterial *crowded = ParseMaterial( "test/crowded", stages.c_str() );
	CHECK( crowded->GetState() == DS_DEFAULTED );

	const idMaterial *loud =
		ParseMaterial( "test/loud", "{ { map _white rgb sound * parm11 } }\n" );
	CHECK( loud->GetState() == DS_PARSED );

	idGolden::BeginLog();
	loud->Print();
	const idStr log = idGolden::EndLog();
	CHECK( log.Find( "OP_TYPE_SOUND" ) >= 0 );
	CHECK( log.Find( "OP_TYPE_MULTIPLY 12" ) >= 0 );
}

// read a gui of three vertexes and indexes, and one surface of a demo
static bool ReadGui( int numVerts, int firstVert, int numIndexes ) {
	static const char *const FILE_NAME = "demos/test_gui.demo";

	idGolden::WaitAfterError();

	idDemoFile demo;
	demo.OpenForWriting( FILE_NAME );

	demo.WriteInt( numVerts );
	for ( int i = 0; i < 3; i++ ) {
		demo.WriteVec3( vec3_origin );
		demo.WriteVec2( vec2_origin );
		for ( int j = 0; j < 3; j++ ) {
			demo.WriteVec3( vec3_origin );
		}
		for ( int j = 0; j < 4; j++ ) {
			demo.WriteUnsignedChar( 255 );
		}
	}

	demo.WriteInt( 3 );
	for ( int i = 0; i < 3; i++ ) {
		demo.WriteInt( i );
	}

	demo.WriteInt( 1 );
	demo.WriteInt( 1 );
	for ( int i = 0; i < 4; i++ ) {
		demo.WriteFloat( 1 );
	}
	demo.WriteInt( firstVert );
	demo.WriteInt( 3 );
	demo.WriteInt( 0 );
	demo.WriteInt( numIndexes );
	demo.WriteHashString( "textures/test/wall" );
	demo.Close();

	demo.OpenForReading( FILE_NAME );

	try {
		idGuiModel gui;
		gui.ReadFromDemo( &demo );
		return true;
	} catch ( const idException & ) {
		return false;
	}
}

TEST( world, damaged_gui_in_demo ) {
	CHECK( ReadGui( 3, 0, 3 ) );

	CHECK( !ReadGui( -3, 0, 3 ) );
	CHECK( !ReadGui( 2000000000, 0, 3 ) );
	CHECK( !ReadGui( 3, 1, 3 ) );
	CHECK( !ReadGui( 3, -1, 3 ) );
	CHECK( !ReadGui( 3, 0, 6 ) );
	CHECK( !ReadGui( 3, 0, -3 ) );
}
