#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"

#include "Golden.h"

/*
==============================================================================

    Loaders of the static models, with the files for them in tests/data

==============================================================================
*/

// the normals in the file are turned like the object, and the triangles share
// the vertexes where they are the same
TEST( model, aseNormals ) {
	const idRenderModel *model =
		renderModelManager->CheckModel( "models/normals.ase" );
	CHECK( model != nullptr );
	CHECK_EQ( model->NumSurfaces(), 1 );

	const srfTriangles_t *tri = model->Surface( 0 )->geometry;
	CHECK_EQ( tri->numIndexes, 6 );
	CHECK_EQ( tri->numVerts, 4 );

	const idVec3 expected( 0.0f, 0.6f, 0.8f );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		CHECK( tri->verts[i].normal.Compare( expected, 0.001f ) );
	}
}
