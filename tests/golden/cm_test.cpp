#include "../../idlib/precompiled.h"

#include "../../cm/CollisionModel.h"
#include "../../sys/sys_public.h"
#include "Golden.h"

/*
==============================================================================

    Collision models: a damaged .cm file is an error, not a crash

==============================================================================
*/

// a triangle and a brush around it, on both sides of a node
static const char *const WEDGE = R"(CM "1.00"

0

collisionModel "%s" {
	vertices { /* numVertices = */ 3
	/* 0 */ ( -8 0 0 )
	/* 1 */ ( 8 0 0 )
	/* 2 */ ( 0 8 0 )
	}
	edges { /* numEdges = */ 4
	/* 0 */ ( 0 0 ) 0 0
	/* 1 */ ( 0 1 ) 0 1
	/* 2 */ ( 1 2 ) 0 1
	/* 3 */ ( 2 0 ) 0 1
	}
	nodes {
	( 0 0 )
	( -1 0 )
	( -1 0 )
	}
	polygons /* polygonMemory = */ 64 {
	3 ( 1 2 3 ) ( 0 0 1 ) 0 ( -8 0 0 ) ( 8 8 0 ) "textures/test/wall"
	}
	brushes /* brushMemory = */ 64 {
	1 {
		( 0 0 1 ) 0
	} ( -8 0 -8 ) ( 8 8 0 ) "solid"
	}
}
)";

// A solid stream of errors is a fatal one. A page can't sleep
static void WaitAfterError() {
	const int start = Sys_Milliseconds();
	while ( Sys_Milliseconds() - start < 110 ) {
	}
}

/*
================
LoadCollisionModel

  the handle, or -1 if the engine said it is an error
================
*/
static cmHandle_t LoadCollisionModel( const char *name, const idStr &text ) {
	idStr file = name;
	file.SetFileExtension( "cm" );
	fileSystem->WriteFile( file, text.c_str(), text.Length() );

	WaitAfterError();

	try {
		return collisionModelManager->LoadModel( name, true );
	} catch ( const idException & ) {
		return -1;
	}
}

TEST( cm, damaged_file ) {
	struct damage_t {
		const char *what, *replacement;
	};

	static constexpr damage_t DAMAGES[] = {
		{ "numVertices = */ 3", "*/ -3" },
		{ "numVertices = */ 3", "*/ 2000000000" },
		{ "numEdges = */ 4", "*/ -4" },
		{ "( 1 2 ) 0 1", "( 1 3 ) 0 1" },
		{ "( 1 2 ) 0 1", "( -1 2 ) 0 1" },
		{ "( 0 0 )\n	( -1", "( 3 0 )\n	( -1" },
		{ "( 0 0 )\n	( -1", "( -2 0 )\n	( -1" },
		{ "nodes {", "vertices { 1 ( 0 0 0 ) } nodes {" },
		{ "3 ( 1 2 3 )", "3 ( 1 2 4 )" },
		{ "3 ( 1 2 3 )", "3 ( 1 2 0 )" },
		{ "3 ( 1 2 3 )", "3 ( 1 2 -4 )" },
		{ "3 ( 1 2 3 )", "-1 ( )" },
		{ "3 ( 1 2 3 )", "1000000 ( 1 2 3 )" },
		{ "1 {", "-1 {" },
		{ "1 {", "1000 {" },
	};

	idGolden::PlayMap( "rooms" );

	const char *name = "models/test/wedge";
	idStr       wedge = va( WEDGE, name );

	const cmHandle_t good = LoadCollisionModel( name, wedge );
	CHECK( good > 0 );

	idVec3 start, end;
	CHECK( collisionModelManager->GetModelEdge( good, 2, start, end ) );
	CHECK( start == idVec3( 8, 0, 0 ) && end == idVec3( 0, 8, 0 ) );

	idFixedWinding winding;
	CHECK( collisionModelManager->GetModelPolygon( good, 0, winding ) );
	CHECK( winding.GetNumPoints() == 3 );
	CHECK( !collisionModelManager->GetModelPolygon( good, 1, winding ) );

	// a point that falls on the triangle says which polygon it was
	trace_t trace;
	collisionModelManager->Translation( &trace, idVec3( 0, 2, 8 ),
		idVec3( 0, 2, -8 ), nullptr, mat3_identity, -1, good, vec3_origin,
		mat3_identity );
	CHECK( trace.fraction < 1.0f );
	CHECK( trace.c.type == CONTACT_TRMVERTEX && trace.c.modelFeature == 0 );

	int number = 0;
	for ( const damage_t &damage : DAMAGES ) {
		const char *badName = va( "models/test/damaged%d", number++ );
		idStr       bad = va( WEDGE, badName );

		CHECK( bad.Find( damage.what ) >= 0 );
		bad.Replace( damage.what, damage.replacement );

		CHECK( LoadCollisionModel( idStr( badName ), bad ) == -1 );
	}

	// what comes after an error still works
	CHECK( collisionModelManager->LoadModel( name, true ) == good );
}
