#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"
#include "../../renderer/Model_local.h"
#include "../../renderer/Model_md3.h"

#include "Golden.h"

#include <bit>
#include <memory>
#include <string>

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

/*
==============================================================================

    Files made here, whole and damaged

    A damaged file is a warning and the default model. That no loader reads
    past the end of it is for the sanitizers to see, the tests try all the
    ways to cut a file off.

==============================================================================
*/

template<class model_t = idRenderModelStatic>
static bool LoadsModel( const char *name, const std::string &file ) {
	fileSystem->WriteFile( name, file.data(), static_cast<int>( file.size() ) );

	model_t model;
	model.InitFromFile( name );
	return !model.IsDefaultModel();
}

// How many of the cut off files still make a model
template<class model_t = idRenderModelStatic>
static int CountCutOff( const char *name, const std::string &file, int step ) {
	int count = 0;
	for ( size_t size = 0; size < file.size(); size += step ) {
		count += LoadsModel<model_t>( name, file.substr( 0, size ) );
	}
	return count;
}

static std::string Replaced(
	std::string text, const std::string &what, const std::string &with ) {
	const size_t start = text.find( what );
	CHECK( start != std::string::npos );
	return text.replace( start, what.size(), with );
}

// The big endian data of LightWave
static std::string BigEndian( unsigned int value, int size ) {
	std::string data;
	while ( size-- ) {
		data += static_cast<char>( value >> size * 8 );
	}
	return data;
}

static std::string LwoFloats( std::initializer_list<float> values ) {
	std::string data;
	for ( float value : values ) {
		data += BigEndian( std::bit_cast<unsigned int>( value ), 4 );
	}
	return data;
}

static std::string LwoShorts( std::initializer_list<int> values ) {
	std::string data;
	for ( int value : values ) {
		data += BigEndian( value, 2 );
	}
	return data;
}

static std::string LwoChunk( const char *type, const std::string &data ) {
	const std::string pad( data.size() & 1, '\0' );
	return type + BigEndian( static_cast<unsigned int>( data.size() ), 4 )
		+ data + pad;
}

struct lwoParts_t {
	std::string points = LwoFloats( { 0, 0, 0, 8, 0, 0, 8, 0, 8, 0, 0, 8 } );
	std::string polygons = LwoShorts( { 3, 0, 1, 2, 3, 0, 2, 3 } );
	std::string polygonTags = LwoShorts( { 0, 0, 1, 0 } );
	std::string texCoords = LwoShorts( { 0 } ) + LwoFloats( { 0.5f, 0.25f } );
	std::string color = LwoShorts( { 2, 1 } ) + LwoFloats( { 1, 0, 1, 0 } );
};

static std::string MakeLwo( const lwoParts_t &parts ) {
	const std::string tag( "_default\0\0", 10 );
	const std::string noName( 2, '\0' );

	return LwoChunk( "FORM",
		"LWO2" + LwoChunk( "TAGS", tag )
			+ LwoChunk( "LAYR", std::string( 18, '\0' ) )
			+ LwoChunk( "PNTS", parts.points )
			+ LwoChunk( "POLS", "FACE" + parts.polygons )
			+ LwoChunk( "PTAG", "SURF" + parts.polygonTags )
			+ LwoChunk(
				"VMAP", "TXUV" + BigEndian( 2, 2 ) + noName + parts.texCoords )
			+ LwoChunk(
				"VMAD", "RGBA" + BigEndian( 4, 2 ) + noName + parts.color )
			+ LwoChunk( "CLIP", "whatever" )
			+ LwoChunk( "SURF",
				tag + noName + "SMAN" + BigEndian( 4, 2 )
					+ LwoFloats( { 1.0f } ) ) );
}

TEST( model, lwo ) {
	const std::string file = MakeLwo( {} );
	fileSystem->WriteFile(
		"models/made.lwo", file.data(), static_cast<int>( file.size() ) );

	idRenderModelStatic model;
	model.InitFromFile( "models/made.lwo" );
	CHECK( !model.IsDefaultModel() );
	CHECK_EQ( model.NumSurfaces(), 1 );

	// the third point has another color in the second triangle
	const srfTriangles_t *tri = model.Surface( 0 )->geometry;
	CHECK_EQ( tri->numIndexes, 6 );
	CHECK_EQ( tri->numVerts, 5 );

	int numTextured = 0;
	int numColored = 0;
	for ( int i = 0; i < tri->numVerts; i++ ) {
		const idDrawVert &vert = tri->verts[i];

		// y and z trade places, and there is only one up in a quad
		CHECK_EQ( vert.xyz.z, 0.0f );
		CHECK_EQ( idMath::Fabs( vert.normal.z ), 1.0f );

		// a point without coordinates has the first of all
		numTextured += vert.st.x == 0.5f && vert.st.y == 0.75f;
		numColored += vert.color[1] == 0 && vert.color[3] == 0;
	}
	CHECK_EQ( numTextured, 5 );
	CHECK_EQ( numColored, 1 );
}

// Exporters forget the type in the size of the file, or a part of a chunk. What
// matters is that every chunk begins before the end
TEST( model, lwoShortSize ) {
	std::string file = MakeLwo( {} );

	file.replace( 4, 4,
		BigEndian( static_cast<unsigned int>( file.size() ) - 8 - 4, 4 ) );
	CHECK( LoadsModel( "models/short.lwo", file ) );

	// what comes after the end is no chunk
	CHECK( LoadsModel( "models/short.lwo", MakeLwo( {} ) + "more" ) );
}

TEST( model, lwoDamaged ) {
	CHECK( LoadsModel( "models/damaged.lwo", MakeLwo( {} ) ) );
	CHECK_EQ( CountCutOff( "models/damaged.lwo", MakeLwo( {} ), 1 ), 0 );

	lwoParts_t parts;
	parts.points.pop_back();
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.polygons = LwoShorts( { 3, 0, 1, 4 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.polygons = LwoShorts( { 1023, 0, 1, 2 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.polygonTags = LwoShorts( { 2, 0 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.polygonTags = LwoShorts( { 0, 1 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.texCoords = LwoShorts( { 4 } ) + LwoFloats( { 0, 0 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );

	parts = {};
	parts.color = LwoShorts( { 0, 2 } ) + LwoFloats( { 0, 0, 0, 0 } );
	CHECK( !LoadsModel( "models/damaged.lwo", MakeLwo( parts ) ) );
}

TEST( model, aseDamaged ) {
	const char *const name = "models/damaged.ase";
	const std::string file = idGolden::ReadFile( "models/normals.ase" ).c_str();
	CHECK( LoadsModel( name, file ) );

	// what is after the vertexes and faces can be missing
	CHECK( CountCutOff( name, file, 7 ) > 0 );

	CHECK( LoadsModel(
		name, Replaced( file, "MATERIAL_REF 0", "MATERIAL_REF 9" ) ) );
	CHECK( LoadsModel(
		name, Replaced( file, "MATERIAL_REF 0", "MATERIAL_REF -9" ) ) );
	CHECK( LoadsModel(
		name, Replaced( file, "_default", std::string( 5000, 'x' ) ) ) );

	CHECK(
		!LoadsModel( name, Replaced( file, "NUMVERTEX 4", "NUMVERTEX -4" ) ) );
	CHECK( !LoadsModel(
		name, Replaced( file, "NUMFACES 2", "NUMFACES 2000000000" ) ) );
	CHECK( !LoadsModel( name, Replaced( file, "C: 3", "C: 4" ) ) );
	CHECK( !LoadsModel( name, Replaced( file, "C: 3", "C: -1" ) ) );
	CHECK( !LoadsModel(
		name, Replaced( file, "TFACE 1 0 2 3", "TFACE 1 0 2 4" ) ) );
	CHECK( !LoadsModel( name,
		Replaced( file, "*MESH_FACENORMAL 0 0 0 1", "*COMMENT 0 0 0 1" ) ) );
	CHECK( !LoadsModel( name,
		Replaced(
			file, "TFACE 1 0 2 3", "TFACE 1 0 2 3 *MESH_TFACE 2 0 0 0" ) ) );
}

// a triangle with colors, that a transform moves up
static const char *const MAYA_TRIANGLE = R"(//Maya ASCII 4.5 scene
createNode transform -n "up";
	setAttr ".t" -type "double3" 0 8 0 ;
createNode mesh -n "shape" -p "up";
	setAttr -s 3 ".uvst[0].uvsp[0:2]" -type "float2" 0 0 1 0 0 1;
	setAttr -s 3 ".vt[0:2]"  0 0 0  8 0 0  0 0 8;
	setAttr -s 3 ".ed[0:2]"  0 1 0  1 2 0  2 0 0;
	setAttr -s 3 ".n[0:2]" -type "float3"  0 1 0  0 1 0  0 1 0;
	setAttr -s 2 ".clr[0:1]"  1 1 1 1  1 0 0 1;
	setAttr -s 1 ".fc[0]" -type "polyFaces"
		f 3 0 1 2
		mu 0 3 0 1 2
		fc 3 0 1 0;
createNode lambert -n "paint";
createNode shadingEngine -n "paintSG";
connectAttr "paint.oc" "paintSG.ss";
connectAttr "shape.iog" "paintSG.dsm";
)";

TEST( model, maya ) {
	fileSystem->WriteFile( "models/made.ma", MAYA_TRIANGLE,
		static_cast<int>( strlen( MAYA_TRIANGLE ) ) );

	idRenderModelStatic model;
	model.InitFromFile( "models/made.ma" );
	CHECK( !model.IsDefaultModel() );
	CHECK_EQ( model.NumSurfaces(), 1 );

	const srfTriangles_t *tri = model.Surface( 0 )->geometry;
	CHECK_EQ( tri->numVerts, 3 );
	CHECK_EQ( tri->numIndexes, 3 );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		CHECK_EQ( tri->verts[i].xyz.z, 8.0f );
		CHECK_EQ( tri->verts[i].normal.z, 1.0f );
		CHECK_EQ( (int)tri->verts[i].color[1],
			tri->verts[i].xyz.x == 8.0f ? 0 : 255 );
	}
}

TEST( model, mayaDamaged ) {
	const char *const name = "models/damaged.ma";
	const std::string file = MAYA_TRIANGLE;

	// a parser that finds the end of the file is an error
	auto damaged = [&]( const char *what, const char *with ) {
		idGolden::WaitAfterError();
		return !LoadsModel( name, Replaced( file, what, with ) );
	};

	CHECK( damaged( "vt[0:2]", "vt[-1:1]" ) );
	CHECK( damaged( "vt[0:2]", "vt[0:2000000000]" ) );
	CHECK( damaged( "f 3 0 1 2", "f 3 0 1 3" ) );
	CHECK( damaged( "f 3 0 1 2", "f 3 0 1 -4" ) );
	CHECK( damaged( "f 3 0 1 2", "f 3 0 1 2 f 3 0 1 2" ) );
	CHECK( damaged( "f 3 0 1 2", "" ) );
	CHECK( damaged( "0 1 0  1 2 0", "0 1 0  7 2 0" ) );
	CHECK( damaged( "mu 0 3 0 1 2", "mu 0 3 0 1 3" ) );
	CHECK( damaged( "fc 3 0 1 0", "fc 3 0 2 0" ) );
	CHECK( damaged( "3 \".n[0:2]", "2 \".n[0:1]" ) );

	// materials that lead to each other
	CHECK( LoadsModel( name,
		Replaced( file, "connectAttr \"shape",
			"connectAttr \"paintSG.oc\" \"paint.c\";\n"
			"connectAttr \"shape" ) ) );
}

template<class T>
static std::string Bytes( const T &value ) {
	return std::string( reinterpret_cast<const char *>( &value ), sizeof( T ) );
}

// one triangle, in two frames
static std::string MakeMd3(
	int numFrames = 2, int numVerts = 3, int lastIndex = 2 ) {
	md3Surface_t surf = {};
	surf.numFrames = numFrames;
	surf.numShaders = 1;
	surf.numVerts = numVerts;
	surf.numTriangles = 1;
	surf.ofsShaders = sizeof( surf );
	surf.ofsTriangles = surf.ofsShaders + sizeof( md3Shader_t );
	surf.ofsSt = surf.ofsTriangles + sizeof( md3Triangle_t );
	surf.ofsXyzNormals = surf.ofsSt + 3 * sizeof( md3St_t );
	surf.ofsEnd = surf.ofsXyzNormals + 6 * sizeof( md3XyzNormal_t );

	md3Header_t header = {};
	header.ident = MD3_IDENT;
	header.version = MD3_VERSION;
	header.numFrames = numFrames;
	header.numSurfaces = 1;
	header.ofsFrames = sizeof( header );
	header.ofsSurfaces = header.ofsFrames + 2 * sizeof( md3Frame_t );
	header.ofsEnd = header.ofsSurfaces + surf.ofsEnd;

	md3Shader_t shader = {};
	idStr::Copynz( shader.name, "_default", sizeof( shader.name ) );

	const md3Triangle_t  triangle = { { 0, 1, lastIndex } };
	const md3XyzNormal_t xyz[6] = { { { 0, 0, 0 }, 0 }, { { 64, 0, 0 }, 0 },
		{ { 0, 64, 0 }, 0 }, { { 0, 0, 64 }, 0 }, { { 64, 0, 64 }, 0 },
		{ { 0, 64, 64 }, 0 } };

	return Bytes( header ) + std::string( 2 * sizeof( md3Frame_t ), '\0' )
		+ Bytes( surf ) + Bytes( shader ) + Bytes( triangle )
		+ std::string( 3 * sizeof( md3St_t ), '\0' ) + Bytes( xyz );
}

TEST( model, md3 ) {
	const std::string file = MakeMd3();
	fileSystem->WriteFile(
		"models/made.md3", file.data(), static_cast<int>( file.size() ) );

	idRenderModelMD3 model;
	model.InitFromFile( "models/made.md3" );
	CHECK( !model.IsDefaultModel() );
	CHECK_EQ( (int)model.IsDynamicModel(), (int)DM_CACHED );

	// an entity can ask for frames there aren't
	for ( float frame : { 0.0f, 1.0f, -5.0f, 1000.0f } ) {
		renderEntity_t entity = {};
		entity.shaderParms[SHADERPARM_MD3_FRAME] = frame;
		entity.shaderParms[SHADERPARM_MD3_LASTFRAME] = frame;

		const std::unique_ptr<idRenderModel> frameModel(
			model.InstantiateDynamicModel( &entity, nullptr, nullptr ) );
		CHECK_EQ( frameModel->NumSurfaces(), 1 );
		CHECK_EQ( frameModel->Surface( 0 )->geometry->verts[0].xyz.z,
			frame >= 1.0f ? 1.0f : 0.0f );
	}
}

TEST( model, md3Damaged ) {
	const char *const name = "models/damaged.md3";

	CHECK_EQ( CountCutOff<idRenderModelMD3>( name, MakeMd3(), 1 ), 0 );
	CHECK( !LoadsModel<idRenderModelMD3>( name, MakeMd3( 0 ) ) );
	CHECK( !LoadsModel<idRenderModelMD3>( name, MakeMd3( 3 ) ) );
	CHECK( !LoadsModel<idRenderModelMD3>( name, MakeMd3( 2, -1 ) ) );
	CHECK( !LoadsModel<idRenderModelMD3>( name, MakeMd3( 2, 1000 ) ) );
	CHECK( !LoadsModel<idRenderModelMD3>( name, MakeMd3( 2, 3, 3 ) ) );

	// the default model stands still
	idRenderModelMD3 model;
	model.InitFromFile( name );
	CHECK_EQ( (int)model.IsDynamicModel(), (int)DM_STATIC );
	CHECK_EQ( model.NumSurfaces(), 1 );
}

TEST( model, md5Damaged ) {
	const char *const name = "models/damaged.md5mesh";
	const std::string file =
		idGolden::ReadFile( "models/figure/figure.md5mesh" ).c_str();
	CHECK( LoadsModel<idRenderModelMD5>( name, file ) );

	// the engine drops out of the level
	auto damaged = [&]( const char *what, const char *with ) {
		idGolden::WaitAfterError();
		try {
			LoadsModel<idRenderModelMD5>( name, Replaced( file, what, with ) );
		} catch ( const idException & ) {
			return true;
		}
		return false;
	};

	CHECK( damaged( "numJoints 5", "numJoints -5" ) );
	CHECK( damaged( "numJoints 5", "numJoints 2000000000" ) );
	CHECK( damaged( "\"leg\" 1", "\"leg\" 3" ) );
	CHECK( damaged( "vert 0 ( 0 0 ) 0 1", "vert 0 ( 0 0 ) -1 1" ) );
	CHECK( damaged( "vert 0 ( 0 0 ) 0 1", "vert 0 ( 0 0 ) 0 -1" ) );
	CHECK( damaged( "vert 0 ( 0 0 ) 0 1", "vert 0 ( 0 0 ) 32 1" ) );
	CHECK( damaged( "tri 0 0 6 4", "tri 0 0 6 32" ) );
	CHECK( damaged( "tri 0 0 6 4", "tri 0 0 -1 4" ) );
}
