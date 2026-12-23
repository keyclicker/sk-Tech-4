#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"
#include "Golden.h"

/*
==============================================================================

    renderbump and renderbumpFlat, with models that are made here

==============================================================================
*/

// each side of the images, few enough to read them in the golden files
const int IMAGE_SIZE = 24;

/*
================
HighDepth

The high poly model is a wall with a dome on it, towards -Y
================
*/
static float HighDepth( float x, float z ) {
	const float r2 = Square( x - 10.0f ) + Square( z - 4.0f );

	return -0.4f * idMath::Sqrt( Max( 0.0f, 14.0f * 14.0f - r2 ) );
}

/*
================
WriteWall

A wall of quads in an ASE file, from -32 to 32 on both axes
================
*/
static void WriteWall( const char *name, const char *material, int quads,
	float ( *depth )( float x, float z ) ) {
	const int verts = quads + 1;
	const int numVerts = verts * verts;
	const int numFaces = quads * quads * 2;

	idStr positions;
	idStr texCoords;
	idStr colors;
	for ( int i = 0; i < numVerts; i++ ) {
		const float s = static_cast<float>( i % verts ) / quads;
		const float t = static_cast<float>( i / verts ) / quads;
		const float x = s * 64.0f - 32.0f;
		const float z = t * 64.0f - 32.0f;

		positions +=
			va( "*MESH_VERTEX %d %.3f %.3f %.3f\n", i, x, depth( x, z ), z );
		texCoords += va( "*MESH_TVERT %d %.3f %.3f 0\n", i, s, t );
		colors += va( "*MESH_VERTCOL %d %.3f %.3f 0.25\n", i, s, t );
	}

	idStr faces;
	idStr texFaces;
	idStr colorFaces;
	for ( int i = 0; i < numFaces; i++ ) {
		const int corner = i / 2 / quads * verts + i / 2 % quads;
		const int a = corner;
		const int b = i & 1 ? corner + verts + 1 : corner + 1;
		const int c = i & 1 ? corner + verts : corner + verts + 1;

		faces += va( "*MESH_FACE %d: A: %d B: %d C: %d AB: 1 BC: 1 CA: 1\n", i,
			a, b, c );
		texFaces += va( "*MESH_TFACE %d %d %d %d\n", i, a, b, c );
		colorFaces += va( "*MESH_CFACE %d %d %d %d\n", i, a, b, c );
	}

	idFile *f = fileSystem->OpenFileWrite( name );
	f->Printf( "*3DSMAX_ASCIIEXPORT 200\n"
			   "*MATERIAL_LIST {\n*MATERIAL_COUNT 1\n*MATERIAL 0 {\n"
			   "*MAP_DIFFUSE {\n*BITMAP \"//base/%s\"\n}\n}\n}\n"
			   "*GEOMOBJECT {\n*MESH {\n",
		material );
	f->Printf( "*MESH_NUMVERTEX %d\n*MESH_NUMFACES %d\n", numVerts, numFaces );

	const auto writeList = [f]( const char *key, const idStr &text ) {
		f->Printf( "*%s {\n", key );
		f->Write( text.c_str(), text.Length() );
		f->Printf( "}\n" );
	};
	writeList( "MESH_VERTEX_LIST", positions );
	writeList( "MESH_FACE_LIST", faces );
	f->Printf( "*MESH_NUMTVERTEX %d\n", numVerts );
	writeList( "MESH_TVERTLIST", texCoords );
	f->Printf( "*MESH_NUMTVFACES %d\n", numFaces );
	writeList( "MESH_TFACELIST", texFaces );
	f->Printf( "*MESH_NUMCVERTEX %d\n", numVerts );
	writeList( "MESH_CVERTLIST", colors );
	f->Printf( "*MESH_NUMCVFACES %d\n", numFaces );
	writeList( "MESH_CFACELIST", colorFaces );

	f->Printf( "}\n*MATERIAL_REF 0\n}\n" );
	fileSystem->CloseFile( f );
}

/*
================
Texels

An image as text, a line for each row
================
*/
static idStr Texels( const char *name ) {
	byte *pic;
	int   width;
	int   height;

	R_LoadImage( name, &pic, &width, &height, nullptr, false );
	if ( !pic ) {
		return va( "no image %s\n", name );
	}

	idStr text = va( "%s, %d x %d\n", name, width, height );
	for ( int i = 0; i < width * height; i++ ) {
		text += va( "%02x%02x%02x%02x%s", pic[i * 4], pic[i * 4 + 1],
			pic[i * 4 + 2], pic[i * 4 + 3], ( i + 1 ) % width ? " " : "\n" );
	}

	R_StaticFree( pic );
	return text;
}

TEST( renderbump, model ) {
	WriteWall( "models/low.ase", "test/renderbump", 2,
		[]( float, float ) { return -4.0f; } );
	WriteWall( "models/high.ase", "_default", 24, HighDepth );

	idGolden::Command( "renderbump models/low.ase\n" );

	CHECK_GOLDEN( "renderbump.txt",
		Texels( "textures/test/bump_local.tga" )
			+ Texels( "textures/test/bump_local_global.tga" )
			+ Texels( "textures/test/bump_local_color.tga" ) );
}

TEST( renderbump, flat ) {
	WriteWall( "models/high.ase", "_default", 24, HighDepth );

	idGolden::Command( va( "renderbumpFlat -size %d %d models/high.ase\n",
		IMAGE_SIZE, IMAGE_SIZE ) );

	CHECK_GOLDEN( "renderbumpflat.txt",
		Texels( "models/high_local.tga" ) + Texels( "models/high_color.tga" ) );
}
