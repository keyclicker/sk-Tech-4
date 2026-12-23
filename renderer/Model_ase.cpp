/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"

#include "Model_ase.h"

#include <algorithm>
#include <iterator>
#include <utility>

/*
======================================================================

    Parses 3D Studio Max ASCII export files.
    The goal is to parse the information into memory exactly as it is
    represented in the file.  Users of the data will then move it
    into a form that is more convenient for them.

======================================================================
*/

class idASEParser {
public:
	idASEParser( const char *buffer, int length );

	// throws idException when the file makes no sense
	std::unique_ptr<aseModel_t> Parse();

private:
	using keyParser_t = void ( idASEParser::* )();

	const char *curpos;
	const char *end;
	char        token[1024];

	std::unique_ptr<aseModel_t> model;
	int                         currentFace;

	// the one that is being read
	aseMaterial_t &Material() { return model->materials.back(); }
	aseObject_t &Object() { return model->objects.back(); }
	aseMesh_t &Mesh() { return Object().mesh; }
	aseFace_t &NextFace();

	bool Is( const char *key ) const { return !strcmp( token, key ); }

	bool GetToken( bool restOfLine );
	void SkipRestOfLine() { GetToken( true ); }
	int GetInt();
	int GetCount();
	float GetFloat();
	idVec3 GetVec3();
	idVec3 GetNormal();

	void ParseBracedBlock( keyParser_t parser );
	void SkipBracedBlock();

	void KeyMapDiffuse();
	void KeyMaterial();
	void KeyMaterialList();
	void KeyNodeTM();
	void KeyVertexList();
	void KeyFaceList();
	void KeyTVertList();
	void KeyTFaceList();
	void KeyCVertList();
	void KeyCFaceList();
	void KeyNormals();
	void KeyMesh();
	void KeyGeomObject();
	void KeyGroup();

	void ParseGeomObject();
};

/*
=================
ASE_Error
=================
*/
[[noreturn]] static void ASE_Error( const char *text ) {
	throw idException( text );
}

/*
=================
idASEParser::idASEParser
=================
*/
idASEParser::idASEParser( const char *buffer, int length )
	: curpos( buffer ), end( buffer + length ), currentFace( 0 ) {
	token[0] = '\0';
}

/*
=================
IsTokenDelimiter

A char past ASCII is one too, whatever the sign of char is
=================
*/
static bool IsTokenDelimiter( char ch ) {
	return static_cast<signed char>( ch ) <= ' ';
}

/*
=================
idASEParser::GetToken

What doesn't fit into the token is dropped
=================
*/
bool idASEParser::GetToken( bool restOfLine ) {
	int length = 0;

	token[0] = '\0';
	if ( curpos == end ) {
		return false;
	}

	// skip over crap
	while ( curpos < end && IsTokenDelimiter( *curpos ) ) {
		curpos++;
	}

	while ( curpos < end ) {
		const char ch = *curpos++;

		if ( ch == '\n' || ch == '\r'
			|| ( !restOfLine && IsTokenDelimiter( ch ) ) ) {
			break;
		}
		if ( length < static_cast<int>( sizeof( token ) ) - 1 ) {
			token[length++] = ch;
		}
	}

	token[length] = '\0';
	return true;
}

int idASEParser::GetInt() {
	GetToken( false );
	return atoi( token );
}

float idASEParser::GetFloat() {
	GetToken( false );
	return atof( token );
}

idVec3 idASEParser::GetVec3() {
	const float x = GetFloat();
	const float y = GetFloat();
	const float z = GetFloat();

	return idVec3( x, y, z );
}

/*
=================
idASEParser::GetCount

Everything that is counted takes some text, which keeps a damaged count from
asking for all the memory
=================
*/
int idASEParser::GetCount() {
	const int count = GetInt();
	if ( count < 0 || count > end - curpos ) {
		ASE_Error( va( "bad count %i", count ) );
	}
	return count;
}

/*
=================
idASEParser::GetNormal

The normals are in the space of the object
=================
*/
idVec3 idASEParser::GetNormal() {
	const idVec3  n = GetVec3();
	const idVec3 *transform = Mesh().transform;

	idVec3 normal =
		n[0] * transform[0] + n[1] * transform[1] + n[2] * transform[2];
	normal.Normalize();
	return normal;
}

/*
=================
idASEParser::NextFace
=================
*/
aseFace_t &idASEParser::NextFace() {
	std::vector<aseFace_t> &faces = Mesh().faces;
	if ( currentFace >= static_cast<int>( faces.size() ) ) {
		ASE_Error( "more face data than faces" );
	}
	return faces[currentFace++];
}

/*
=================
idASEParser::ParseBracedBlock

Calls the parser for every token that is no brace
=================
*/
void idASEParser::ParseBracedBlock( keyParser_t parser ) {
	int indent = 0;

	while ( GetToken( false ) ) {
		if ( Is( "{" ) ) {
			indent++;
		} else if ( Is( "}" ) ) {
			indent--;
			if ( indent == 0 ) {
				break;
			} else if ( indent < 0 ) {
				ASE_Error( "unexpected '}'" );
			}
		} else if ( parser ) {
			( this->*parser )();
		}
	}
}

void idASEParser::SkipBracedBlock() {
	ParseBracedBlock( nullptr );
}

void idASEParser::KeyMapDiffuse() {
	if ( Is( "*BITMAP" ) ) {
		GetToken( false );

		// remove the quotes
		idStr bitmap = token[0] ? token + 1 : "";
		if ( const int quote = bitmap.Find( '"' ); quote != -1 ) {
			bitmap.CapLength( quote );
		}

		// convert the 3DSMax material pathname to a qpath
		bitmap.BackSlashesToSlashes();
		Material().name = fileSystem->OSPathToRelativePath( bitmap );
	} else if ( Is( "*UVW_U_OFFSET" ) ) {
		Material().uOffset = GetFloat();
	} else if ( Is( "*UVW_V_OFFSET" ) ) {
		Material().vOffset = GetFloat();
	} else if ( Is( "*UVW_U_TILING" ) ) {
		Material().uTiling = GetFloat();
	} else if ( Is( "*UVW_V_TILING" ) ) {
		Material().vTiling = GetFloat();
	} else if ( Is( "*UVW_ANGLE" ) ) {
		Material().angle = GetFloat();
	}
}

void idASEParser::KeyMaterial() {
	if ( Is( "*MAP_DIFFUSE" ) ) {
		ParseBracedBlock( &idASEParser::KeyMapDiffuse );
	}
}

void idASEParser::KeyMaterialList() {
	if ( Is( "*MATERIAL" ) ) {
		model->materials.emplace_back();
		ParseBracedBlock( &idASEParser::KeyMaterial );
	}
}

void idASEParser::KeyNodeTM() {
	if ( Is( "*TM_ROW0" ) ) {
		Mesh().transform[0] = GetVec3();
	} else if ( Is( "*TM_ROW1" ) ) {
		Mesh().transform[1] = GetVec3();
	} else if ( Is( "*TM_ROW2" ) ) {
		Mesh().transform[2] = GetVec3();
	}
}

void idASEParser::KeyVertexList() {
	if ( !Is( "*MESH_VERTEX" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_VERTEX_LIST", token ) );
	}

	GetToken( false ); // skip number
	Mesh().vertexes.push_back( GetVec3() );
}

void idASEParser::KeyFaceList() {
	if ( !Is( "*MESH_FACE" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_FACE_LIST", token ) );
	}

	aseFace_t face = {};

	GetToken( false ); // skip face number

	// we are flipping the order here to change the front/back facing
	// from 3DS to our standard (clockwise facing out)
	for ( int vertex : { 0, 2, 1 } ) {
		GetToken( false ); // skip label
		face.vertexNum[vertex] = GetInt();
		face.vertexNormals[vertex].Zero();
		face.cVertexNum[vertex] = -1;
	}

	// the material id and smoothing groups
	SkipRestOfLine();

	Mesh().faces.push_back( face );
}

void idASEParser::KeyTFaceList() {
	if ( !Is( "*MESH_TFACE" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_TFACELIST", token ) );
	}

	aseFace_t &face = NextFace();

	GetToken( false ); // skip face number
	for ( int vertex : { 0, 2, 1 } ) {
		face.tVertexNum[vertex] = GetInt();
	}
}

void idASEParser::KeyCFaceList() {
	if ( !Is( "*MESH_CFACE" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_CFACELIST", token ) );
	}

	aseFace_t &face = NextFace();

	GetToken( false ); // skip face number
	for ( int vertex : { 0, 2, 1 } ) {
		face.cVertexNum[vertex] = GetInt();
	}
}

void idASEParser::KeyTVertList() {
	if ( !Is( "*MESH_TVERT" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_TVERTLIST", token ) );
	}

	GetToken( false ); // skip number
	const float u = GetFloat();

	// our OpenGL second texture axis is inverted from MAX's sense
	GetToken( false );
	const float v = 1.0 - atof( token );

	GetToken( false ); // skip w
	Mesh().tvertexes.emplace_back( u, v );
}

void idASEParser::KeyCVertList() {
	if ( !Is( "*MESH_VERTCOL" ) ) {
		ASE_Error( va( "unknown token '%s' in MESH_CVERTLIST", token ) );
	}

	GetToken( false ); // skip number
	Mesh().cvertexes.push_back( GetVec3() );
}

void idASEParser::KeyNormals() {
	aseMesh_t &mesh = Mesh();

	if ( Is( "*MESH_FACENORMAL" ) ) {
		if ( GetInt() != currentFace ) {
			ASE_Error( "MESH_NORMALS has the faces in another order" );
		}

		NextFace();
		GetVec3();
		mesh.normalsParsed = true;
	} else if ( Is( "*MESH_VERTEXNORMAL" ) ) {
		if ( currentFace == 0 ) {
			ASE_Error( "MESH_VERTEXNORMAL before a MESH_FACENORMAL" );
		}

		aseFace_t &face = mesh.faces[currentFace - 1];
		const int  num = GetInt();
		const int *corner =
			std::find( face.vertexNum, std::end( face.vertexNum ), num );
		if ( corner == std::end( face.vertexNum ) ) {
			ASE_Error( "MESH_NORMALS vertex index doesn't match face" );
		}

		face.vertexNormals[corner - face.vertexNum] = GetNormal();
	}
}

void idASEParser::KeyMesh() {
	aseMesh_t &mesh = Mesh();

	if ( Is( "*MESH_NUMVERTEX" ) ) {
		mesh.numVertexes = GetCount();
	} else if ( Is( "*MESH_NUMTVERTEX" ) ) {
		mesh.numTVertexes = GetCount();
	} else if ( Is( "*MESH_NUMCVERTEX" ) ) {
		mesh.numCVertexes = GetCount();
	} else if ( Is( "*MESH_NUMFACES" ) ) {
		mesh.numFaces = GetCount();
	} else if ( Is( "*MESH_NUMTVFACES" ) ) {
		mesh.numTVFaces = GetCount();
		if ( mesh.numTVFaces != mesh.numFaces ) {
			ASE_Error( "MESH_NUMTVFACES != MESH_NUMFACES" );
		}
	} else if ( Is( "*MESH_VERTEX_LIST" ) ) {
		mesh.vertexes.clear();
		mesh.vertexes.reserve( mesh.numVertexes );
		ParseBracedBlock( &idASEParser::KeyVertexList );
	} else if ( Is( "*MESH_TVERTLIST" ) ) {
		mesh.tvertexes.clear();
		mesh.tvertexes.reserve( mesh.numTVertexes );
		ParseBracedBlock( &idASEParser::KeyTVertList );
	} else if ( Is( "*MESH_CVERTLIST" ) ) {
		mesh.cvertexes.clear();
		mesh.cvertexes.reserve( mesh.numCVertexes );
		ParseBracedBlock( &idASEParser::KeyCVertList );
	} else if ( Is( "*MESH_FACE_LIST" ) ) {
		mesh.faces.clear();
		mesh.faces.reserve( mesh.numFaces );
		ParseBracedBlock( &idASEParser::KeyFaceList );
	} else if ( Is( "*MESH_TFACELIST" ) ) {
		currentFace = 0;
		ParseBracedBlock( &idASEParser::KeyTFaceList );
	} else if ( Is( "*MESH_CFACELIST" ) ) {
		currentFace = 0;
		ParseBracedBlock( &idASEParser::KeyCFaceList );
	} else if ( Is( "*MESH_NORMALS" ) ) {
		currentFace = 0;
		ParseBracedBlock( &idASEParser::KeyNormals );
	}
}

void idASEParser::KeyGeomObject() {
	if ( Is( "*NODE_NAME" ) || Is( "*NODE_PARENT" ) || Is( "*PROP_MOTIONBLUR" )
		|| Is( "*PROP_CASTSHADOW" ) || Is( "*PROP_RECVSHADOW" ) ) {
		SkipRestOfLine();
	} else if ( Is( "*NODE_TM" ) || Is( "*TM_ANIMATION" ) ) {
		ParseBracedBlock( &idASEParser::KeyNodeTM );
	} else if ( Is( "*MESH" ) ) {
		ParseBracedBlock( &idASEParser::KeyMesh );
	} else if ( Is( "*MATERIAL_REF" ) ) {
		Object().materialRef = GetInt();
	} else if ( Is( "*MESH_ANIMATION" ) ) {
		// a mesh for every frame, nothing here is animated with them
		SkipBracedBlock();
	}
}

void idASEParser::ParseGeomObject() {
	model->objects.emplace_back();
	ParseBracedBlock( &idASEParser::KeyGeomObject );
}

void idASEParser::KeyGroup() {
	if ( Is( "*GEOMOBJECT" ) ) {
		ParseGeomObject();
	}
}

/*
=================
idASEParser::Parse
=================
*/
std::unique_ptr<aseModel_t> idASEParser::Parse() {
	model = std::make_unique<aseModel_t>();

	while ( GetToken( false ) ) {
		if ( Is( "*3DSMAX_ASCIIEXPORT" ) || Is( "*COMMENT" ) ) {
			SkipRestOfLine();
		} else if ( Is( "*SCENE" ) || Is( "*SHAPEOBJECT" )
			|| Is( "*CAMERAOBJECT" ) ) {
			SkipBracedBlock();
		} else if ( Is( "*GROUP" ) ) {
			GetToken( false ); // group name
			ParseBracedBlock( &idASEParser::KeyGroup );
		} else if ( Is( "*MATERIAL_LIST" ) ) {
			ParseBracedBlock( &idASEParser::KeyMaterialList );
		} else if ( Is( "*GEOMOBJECT" ) ) {
			ParseGeomObject();
		} else if ( token[0] ) {
			common->Printf( "Unknown token '%s'\n", token );
		}
	}

	return std::move( model );
}

/*
=================
ASE_Load
=================
*/
std::unique_ptr<aseModel_t> ASE_Load( const char *fileName ) {
	char     *buf;
	ID_TIME_T timeStamp;
	const int length =
		fileSystem->ReadFile( fileName, (void **)&buf, &timeStamp );
	if ( !buf ) {
		return nullptr;
	}

	std::unique_ptr<aseModel_t> ase;
	try {
		ase = idASEParser( buf, length ).Parse();
		ase->timeStamp = timeStamp;
	} catch ( const idException &e ) {
		common->Warning( "ASE file '%s': %s", fileName, e.error );
	}

	fileSystem->FreeFile( buf );

	return ase;
}
