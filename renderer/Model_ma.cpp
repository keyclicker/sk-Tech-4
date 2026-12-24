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

#include "Model_ma.h"

#include <deque>
#include <string>
#include <unordered_map>
#include <utility>

/*
======================================================================

    Parses Maya ASCII files.

======================================================================
*/

struct maTransform_t {
	idVec3               translate = idVec3( 0.0f, 0.0f, 0.0f );
	idVec3               rotate = idVec3( 0.0f, 0.0f, 0.0f );
	idVec3               scale = idVec3( 1.0f, 1.0f, 1.0f );
	const maTransform_t *parent = nullptr;
};

// a file, or a material that leads to one
struct maMaterialNode_t {
	idStr                   path; // of a file
	const maMaterialNode_t *child = nullptr;
	const maMaterialNode_t *file = nullptr;
};

struct maNodeHeader_t {
	idStr name;
	idStr parent;
};

struct maAttribHeader_t {
	idStr name;
	int   size = 0;
};

// what is only needed until the mesh is complete
struct maMeshNode_t {
	idStr                name;
	idStr                materialName;
	const maTransform_t *transform = nullptr;

	std::vector<idVec4> vertTransforms; // w is the vertex
	std::vector<idVec3> edges;          // two vertexes, and 1 for a smooth one
	std::vector<idVec3> normals;
};

class idMAParser {
public:
	idMAParser( const char *buffer, int length, const char *fileName );

	// throws idException when the file makes no sense
	std::unique_ptr<maModel_t> Parse();

private:
	idParser parser;
	int      length; // of the file

	std::unique_ptr<maModel_t> model;
	std::vector<maMeshNode_t>  meshNodes; // for each object of the model

	// a later node can take the name of an earlier one, which its children
	// still point to
	std::deque<maTransform_t>                        transforms;
	std::unordered_map<std::string, maTransform_t *> transformNames;

	std::deque<maMaterialNode_t>                        materialNodes;
	std::unordered_map<std::string, maMaterialNode_t *> materialNames;
	std::unordered_map<std::string, maMaterialNode_t *> fileNames;

	// the one that is being read
	maMesh_t &Mesh() { return model->objects.back().mesh; }
	maMeshNode_t &MeshNode() { return meshNodes.back(); }

	[[noreturn]] void Error( const char *text ) const;

	bool IsNodeComplete( const idToken &token );
	bool NextAttribute();
	maNodeHeader_t ParseNodeHeader();
	maAttribHeader_t ParseAttribHeader();
	bool ParseHeaderIndex( const maAttribHeader_t &header, int &minIndex,
		int &maxIndex, const char *skipString = nullptr );
	void SkipType( const char *type );
	idVec3 ParsePosition();
	idVec3 ParseVec3();

	template<class T>
	bool ParseRange( const maAttribHeader_t &header, std::vector<T> &list,
		int &minIndex, int &maxIndex, const char *skipString = nullptr );

	void ParseCreateNode();
	void ParseConnectAttr();
	void ParseTransform();
	void ParseFileNode();
	void ParseMaterialNode();

	void ParseMesh();
	void ParseVertex( const maAttribHeader_t &header );
	void ParseVertexTransforms( const maAttribHeader_t &header );
	void ParseEdge( const maAttribHeader_t &header );
	void ParseNormal( const maAttribHeader_t &header );
	void ParseFace( const maAttribHeader_t &header );
	void ParseColor( const maAttribHeader_t &header );
	void ParseTVert( const maAttribHeader_t &header );

	const idVec3 &FaceEdge( const maFace_t &face, int num ) const;
	bool GetSharedNormal( int faceNum, int vertNum, idVec3 &normal );
	void FinishMesh();
	void ApplyTransformation( maMesh_t &mesh, const maTransform_t *transform );
	int AddMaterial( const idStr &materialName );
};

/*
=================
idMAParser::idMAParser
=================
*/
idMAParser::idMAParser( const char *buffer, int length, const char *fileName )
	: length( length ) {
	parser.SetFlags( LEXFL_NOSTRINGCONCAT );
	parser.LoadMemory( buffer, length, fileName );
}

void idMAParser::Error( const char *text ) const {
	throw idException( text );
}

// The node with a name, null without one
template<class T>
static T *MA_FindNode(
	const std::unordered_map<std::string, T *> &nodes, const idStr &name ) {
	const auto node = nodes.find( name.c_str() );
	return node != nodes.end() ? node->second : nullptr;
}

/*
=================
idMAParser::ParseNodeHeader
=================
*/
maNodeHeader_t idMAParser::ParseNodeHeader() {
	maNodeHeader_t header;
	idToken        token;

	while ( parser.ReadToken( &token ) ) {
		if ( !token.Icmp( "-" ) ) {
			parser.ReadToken( &token );
			if ( !token.Icmp( "n" ) ) {
				parser.ReadToken( &token );
				header.name = token;
			} else if ( !token.Icmp( "p" ) ) {
				parser.ReadToken( &token );
				header.parent = token;
			}
		} else if ( !token.Icmp( ";" ) ) {
			break;
		}
	}
	return header;
}

/*
=================
idMAParser::ParseHeaderIndex

Reads the "[first:last]" of an attribute, false when there is none
=================
*/
bool idMAParser::ParseHeaderIndex( const maAttribHeader_t &header,
	int &minIndex, int &maxIndex, const char *skipString ) {
	idParser miniParse;
	idToken  token;

	miniParse.LoadMemory(
		header.name, header.name.Length(), "MayaAttributeHeader" );
	if ( skipString ) {
		miniParse.SkipUntilString( skipString );
	}

	if ( !miniParse.SkipUntilString( "[" ) ) {
		// This was just a header
		return false;
	}
	minIndex = miniParse.ParseInt();
	miniParse.ReadToken( &token );
	if ( !token.Icmp( "]" ) ) {
		maxIndex = minIndex;
	} else {
		maxIndex = miniParse.ParseInt();
	}

	// Every element takes some text
	if ( minIndex < 0 || maxIndex >= length ) {
		Error( va( "bad index in '%s'", header.name.c_str() ) );
	}
	return true;
}

/*
=================
idMAParser::ParseRange

Makes room for the elements an attribute has, false when it has none
=================
*/
template<class T>
bool idMAParser::ParseRange( const maAttribHeader_t &header,
	std::vector<T> &list, int &minIndex, int &maxIndex,
	const char *skipString ) {
	if ( !ParseHeaderIndex( header, minIndex, maxIndex, skipString ) ) {
		return false;
	}

	if ( maxIndex >= static_cast<int>( list.size() ) ) {
		list.resize( Max( maxIndex + 1, Min( header.size, length ) ) );
	}
	return true;
}

maAttribHeader_t idMAParser::ParseAttribHeader() {
	maAttribHeader_t header;
	idToken          token;

	parser.ReadToken( &token );
	if ( !token.Icmp( "-" ) ) {
		parser.ReadToken( &token );
		if ( !token.Icmp( "s" ) ) {
			header.size = parser.ParseInt();
			parser.ReadToken( &token );
		}
	}
	header.name = token;
	return header;
}

/*
=================
idMAParser::SkipType

Skips the "-type name" some attributes have before their data
=================
*/
void idMAParser::SkipType( const char *type ) {
	idToken dash, token;

	parser.ReadToken( &dash );
	if ( !dash.Icmp( "-" ) ) {
		parser.ReadToken( &token );
		if ( !token.Icmp( "type" ) ) {
			parser.SkipUntilString( type );
			return;
		}
		parser.UnreadToken( &token );
	}
	parser.UnreadToken( &dash );
}

// We need to flip y and z because of the maya coordinate system
idVec3 idMAParser::ParsePosition() {
	idVec3 vec;

	vec.x = parser.ParseFloat();
	vec.z = parser.ParseFloat();
	vec.y = -parser.ParseFloat();
	return vec;
}

idVec3 idMAParser::ParseVec3() {
	if ( !parser.SkipUntilString( "double3" ) ) {
		Error( "invalid vector" );
	}

	idVec3 vec;

	vec.x = parser.ParseFloat();
	vec.z = parser.ParseFloat();
	vec.y = parser.ParseFloat();
	return vec;
}

/*
=================
idMAParser::IsNodeComplete

The token that starts the next node is left for the next one
=================
*/
bool idMAParser::IsNodeComplete( const idToken &token ) {
	return !token.Icmp( "createNode" ) || !token.Icmp( "connectAttr" )
		|| !token.Icmp( "select" );
}

/*
=================
idMAParser::NextAttribute

Goes past the next setAttr of the node, false when there is no other
=================
*/
bool idMAParser::NextAttribute() {
	idToken token;

	while ( parser.ReadToken( &token ) ) {
		if ( IsNodeComplete( token ) ) {
			parser.UnreadToken( &token );
			return false;
		}
		if ( !token.Icmp( "setAttr" ) ) {
			return true;
		}
	}
	return false;
}

void idMAParser::ParseTransform() {
	const maNodeHeader_t header = ParseNodeHeader();
	maTransform_t        transform;

	while ( NextAttribute() ) {
		idToken token;

		parser.ReadToken( &token );
		if ( !token.Icmp( ".t" ) ) {
			transform.translate = ParseVec3();
			transform.translate.y *= -1;
		} else if ( !token.Icmp( ".r" ) ) {
			transform.rotate = ParseVec3();
		} else if ( !token.Icmp( ".s" ) ) {
			transform.scale = ParseVec3();
		} else {
			parser.SkipRestOfLine();
		}
	}

	transform.parent = MA_FindNode( transformNames, header.parent );

	transforms.push_back( transform );
	transformNames[header.name.c_str()] = &transforms.back();
}

void idMAParser::ParseVertex( const maAttribHeader_t &header ) {
	std::vector<idVec3> &vertexes = Mesh().vertexes;

	int minIndex, maxIndex;
	if ( !ParseRange( header, vertexes, minIndex, maxIndex ) ) {
		return;
	}

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		vertexes[i] = ParsePosition();
	}
}

void idMAParser::ParseVertexTransforms( const maAttribHeader_t &header ) {
	int minIndex, maxIndex;
	if ( !ParseHeaderIndex( header, minIndex, maxIndex ) ) {
		return;
	}

	SkipType( "float3" );

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		const idVec3 offset = ParsePosition();

		MeshNode().vertTransforms.emplace_back(
			offset.x, offset.y, offset.z, i );
	}
}

void idMAParser::ParseEdge( const maAttribHeader_t &header ) {
	std::vector<idVec3> &edges = MeshNode().edges;

	int minIndex, maxIndex;
	if ( !ParseRange( header, edges, minIndex, maxIndex ) ) {
		return;
	}

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		edges[i].x = parser.ParseFloat();
		edges[i].y = parser.ParseFloat();
		edges[i].z = parser.ParseFloat();
	}
}

void idMAParser::ParseNormal( const maAttribHeader_t &header ) {
	std::vector<idVec3> &normals = MeshNode().normals;

	int minIndex, maxIndex;
	if ( !ParseRange( header, normals, minIndex, maxIndex ) ) {
		return;
	}

	SkipType( "float3" );

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		// Adjust the normals for the change in coordinate systems
		normals[i] = ParsePosition();
		normals[i].Normalize();
	}

	Mesh().normalsParsed = true;
}

void idMAParser::ParseFace( const maAttribHeader_t &header ) {
	std::vector<maFace_t> &faces = Mesh().faces;

	int minIndex, maxIndex;
	if ( !ParseRange( header, faces, minIndex, maxIndex ) ) {
		return;
	}

	// The three numbers of the current face
	int  currentFace = minIndex - 1;
	auto parseCorners = [&]( int ( maFace_t::*corners )[3], const char *what ) {
		if ( parser.ParseInt() != 3 ) {
			Error( va( "%s is not for a triangle", what ) );
		}
		if ( currentFace < minIndex || currentFace > maxIndex ) {
			Error( va( "%s of no face", what ) );
		}
		for ( int &corner : faces[currentFace].*corners ) {
			corner = parser.ParseInt();
		}
	};

	idToken token;
	while ( parser.ReadToken( &token ) ) {
		if ( IsNodeComplete( token ) ) {
			parser.UnreadToken( &token );
			break;
		}

		if ( !token.Icmp( "f" ) ) {
			// Increment the face number because a new face always starts with
			// an "f" token
			currentFace++;

			// We cannot reorder edges until later because the normal processing
			// assumes the edges are in the original order
			parseCorners( &maFace_t::edge, "face" );

			for ( int &color : faces[currentFace].vertexColors ) {
				color = -1;
			}
		} else if ( !token.Icmp( "mu" ) ) {
			parser.ParseInt(); // the set of texture coordinates
			parseCorners( &maFace_t::tVertexNum, "texture coordinate" );
		} else if ( !token.Icmp( "mf" ) ) {
			parseCorners( &maFace_t::tVertexNum, "texture coordinate" );
		} else if ( !token.Icmp( "fc" ) ) {
			parseCorners( &maFace_t::vertexColors, "vertex color" );
		}
	}
}

void idMAParser::ParseColor( const maAttribHeader_t &header ) {
	std::vector<idVec4> &colors = Mesh().colors;

	int minIndex, maxIndex;
	if ( !ParseRange( header, colors, minIndex, maxIndex ) ) {
		return;
	}

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		for ( int j = 0; j < 4; j++ ) {
			colors[i][j] = parser.ParseFloat();
		}
	}
}

void idMAParser::ParseTVert( const maAttribHeader_t &header ) {
	// This is not the texture coordinates. It is just the name so ignore it
	if ( header.name.Find( "uvsn" ) != -1 ) {
		return;
	}

	std::vector<idVec2> &tvertexes = Mesh().tvertexes;

	int minIndex, maxIndex;
	if ( !ParseRange( header, tvertexes, minIndex, maxIndex, "uvsp" ) ) {
		return;
	}

	SkipType( "float2" );

	for ( int i = minIndex; i <= maxIndex; i++ ) {
		tvertexes[i].x = parser.ParseFloat();
		tvertexes[i].y = 1.0f - parser.ParseFloat();
	}
}

/*
=================
idMAParser::FaceEdge

A negative number is an edge the other way around
=================
*/
const idVec3 &idMAParser::FaceEdge( const maFace_t &face, int num ) const {
	const std::vector<idVec3> &edges = meshNodes.back().edges;

	const int edge =
		face.edge[num] < 0 ? -( face.edge[num] + 1 ) : face.edge[num];
	if ( edge >= static_cast<int>( edges.size() ) ) {
		Error( va( "bad edge index %i", face.edge[num] ) );
	}
	return edges[edge];
}

/*
=================
idMAParser::GetSharedNormal

The normal of an earlier face, when a smooth edge joins this one to it
=================
*/
bool idMAParser::GetSharedNormal( int faceNum, int vertNum, idVec3 &normal ) {
	const std::vector<maFace_t> &faces = Mesh().faces;
	const int                    vertex = faces[faceNum].vertexNum[vertNum];

	// Find a smooth edge on this face that contains the vert
	bool isShared = false;
	for ( int i = 0; i < 3 && !isShared; i++ ) {
		const idVec3 &edge = FaceEdge( faces[faceNum], i );

		isShared = edge.z == 1 && ( edge.x == vertex || edge.y == vertex );
	}
	if ( !isShared ) {
		return false;
	}

	// The last face before this one that has the vert
	for ( int i = faceNum - 1; i >= 0; i-- ) {
		for ( int j = 0; j < 3; j++ ) {
			if ( faces[i].vertexNum[j] == vertex ) {
				normal = faces[i].vertexNormals[j];
				return true;
			}
		}
	}
	return false;
}

/*
=================
idMAParser::FinishMesh
=================
*/
void idMAParser::FinishMesh() {
	maMesh_t           &mesh = Mesh();
	const maMeshNode_t &node = MeshNode();

	// Get the verts from the edge
	for ( maFace_t &face : mesh.faces ) {
		for ( int j = 0; j < 3; j++ ) {
			const idVec3 &edge = FaceEdge( face, j );

			face.vertexNum[j] = face.edge[j] < 0 ? edge.y : edge.x;
		}
	}

	// Get the normals
	if ( mesh.normalsParsed ) {
		size_t nextNormal = 0;

		for ( int i = 0; i < static_cast<int>( mesh.faces.size() ); i++ ) {
			for ( int j = 0; j < 3; j++ ) {
				idVec3 &normal = mesh.faces[i].vertexNormals[j];

				if ( GetSharedNormal( i, j, normal ) ) {
					continue;
				}

				// The vertex is not shared so get the next normal
				if ( nextNormal >= node.normals.size() ) {
					Error( "more normals used than there are" );
				}
				normal = node.normals[nextNormal++];
			}
		}
	}

	// Now that the normals are good...lets reorder the verts to make the tris
	// face the right way
	for ( maFace_t &face : mesh.faces ) {
		std::swap( face.vertexNum[1], face.vertexNum[2] );
		std::swap( face.vertexNormals[1], face.vertexNormals[2] );
		std::swap( face.tVertexNum[1], face.tVertexNum[2] );
		std::swap( face.vertexColors[1], face.vertexColors[2] );
	}

	// Now apply the pt transformations
	for ( const idVec4 &offset : node.vertTransforms ) {
		if ( offset.w >= mesh.vertexes.size() ) {
			Error( "an offset for a vertex that isn't there" );
		}
		mesh.vertexes[static_cast<int>( offset.w )] += offset.ToVec3();
	}
}

void idMAParser::ParseMesh() {
	const maNodeHeader_t header = ParseNodeHeader();

	model->objects.emplace_back();
	meshNodes.emplace_back();
	MeshNode().name = header.name;
	MeshNode().transform = MA_FindNode( transformNames, header.parent );

	while ( NextAttribute() ) {
		const maAttribHeader_t attrib = ParseAttribHeader();

		if ( attrib.name.Find( ".vt" ) != -1 ) {
			ParseVertex( attrib );
		} else if ( attrib.name.Find( ".ed" ) != -1 ) {
			ParseEdge( attrib );
		} else if ( attrib.name.Find( ".pt" ) != -1 ) {
			ParseVertexTransforms( attrib );
		} else if ( attrib.name.Find( ".n" ) != -1 ) {
			ParseNormal( attrib );
		} else if ( attrib.name.Find( ".fc" ) != -1 ) {
			ParseFace( attrib );
		} else if ( attrib.name.Find( ".clr" ) != -1 ) {
			ParseColor( attrib );
		} else if ( attrib.name.Find( ".uvst" ) != -1 ) {
			ParseTVert( attrib );
		} else {
			parser.SkipRestOfLine();
		}
	}

	FinishMesh();
}

void idMAParser::ParseFileNode() {
	const maNodeHeader_t header = ParseNodeHeader();

	while ( NextAttribute() ) {
		if ( ParseAttribHeader().name.Find( ".ftn" ) == -1 ) {
			parser.SkipRestOfLine();
			continue;
		}

		idToken token;
		parser.SkipUntilString( "string" );
		parser.ReadToken( &token );
		if ( !token.Icmp( "(" ) ) {
			parser.ReadToken( &token );
		}

		materialNodes.emplace_back();
		materialNodes.back().path = token;
		fileNames[header.name.c_str()] = &materialNodes.back();
	}
}

void idMAParser::ParseMaterialNode() {
	const maNodeHeader_t header = ParseNodeHeader();

	materialNodes.emplace_back();
	materialNames[header.name.c_str()] = &materialNodes.back();
}

void idMAParser::ParseCreateNode() {
	idToken token;
	parser.ReadToken( &token );

	if ( !token.Icmp( "transform" ) ) {
		ParseTransform();
	} else if ( !token.Icmp( "mesh" ) ) {
		ParseMesh();
	} else if ( !token.Icmp( "file" ) ) {
		ParseFileNode();
	} else if ( !token.Icmp( "shadingEngine" ) || !token.Icmp( "lambert" )
		|| !token.Icmp( "phong" ) || !token.Icmp( "blinn" ) ) {
		ParseMaterialNode();
	}
}

/*
=================
idMAParser::AddMaterial
=================
*/
int idMAParser::AddMaterial( const idStr &materialName ) {
	const maMaterialNode_t *node = MA_FindNode( materialNames, materialName );

	// Iterate down the tree until we get a file, it can't be deeper than all
	// the nodes unless it goes in circles
	for ( size_t i = 0; i < materialNodes.size() && node && !node->file; i++ ) {
		node = node->child;
	}
	if ( !node || !node->file ) {
		return -1;
	}

	// Remove the OS stuff
	maMaterial_t material;
	material.name = fileSystem->OSPathToRelativePath( node->file->path );

	model->materials.push_back( material );
	return static_cast<int>( model->materials.size() ) - 1;
}

/*
=================
idMAParser::ParseConnectAttr
=================
*/
void idMAParser::ParseConnectAttr() {
	auto parseAttribute = [this]( idStr &name, idStr &type ) {
		idToken token;
		parser.ReadToken( &token );

		const int dot = token.Find( '.' );
		if ( dot == -1 ) {
			Error( "invalid connectAttr" );
		}
		name = token.Left( dot );
		type = token.Right( token.Length() - dot - 1 );
	};

	idStr srcName, srcType;
	idStr destName, destType;

	parseAttribute( srcName, srcType );
	parseAttribute( destName, destType );

	if ( srcType.Find( "oc" ) != -1 ) {
		if ( maMaterialNode_t *dest = MA_FindNode( materialNames, destName ) ) {
			// Is this attribute a material node attribute
			if ( const maMaterialNode_t *child =
					 MA_FindNode( materialNames, srcName ) ) {
				dest->child = child;
			}

			// Is this attribute a file node
			if ( const maMaterialNode_t *file =
					 MA_FindNode( fileNames, srcName ) ) {
				dest->file = file;
			}
		}
	}

	if ( srcType.Find( "iog" ) != -1 ) {
		// Is this an attribute for one of our meshes
		for ( maMeshNode_t &node : meshNodes ) {
			if ( node.name == srcName ) {
				node.materialName = destName;
				break;
			}
		}
	}
}

static void MA_BuildScale( idMat4 &mat, float x, float y, float z ) {
	mat.Identity();
	mat[0][0] = x;
	mat[1][1] = y;
	mat[2][2] = z;
}

static void MA_BuildAxisRotation( idMat4 &mat, float ang, int axis ) {
	float sinAng = idMath::Sin( ang );
	float cosAng = idMath::Cos( ang );

	mat.Identity();
	switch ( axis ) {
		case 0: // x
			mat[1][1] = cosAng;
			mat[1][2] = sinAng;
			mat[2][1] = -sinAng;
			mat[2][2] = cosAng;
			break;
		case 1: // y
			mat[0][0] = cosAng;
			mat[0][2] = -sinAng;
			mat[2][0] = sinAng;
			mat[2][2] = cosAng;
			break;
		case 2: // z
			mat[0][0] = cosAng;
			mat[0][1] = sinAng;
			mat[1][0] = -sinAng;
			mat[1][1] = cosAng;
			break;
	}
}

/*
=================
idMAParser::ApplyTransformation
=================
*/
void idMAParser::ApplyTransformation(
	maMesh_t &mesh, const maTransform_t *transform ) {
	for ( ; transform; transform = transform->parent ) {
		idMat4 rotx, roty, rotz;
		idMat4 scale;

		MA_BuildAxisRotation( rotx, DEG2RAD( -transform->rotate.x ), 0 );
		MA_BuildAxisRotation( roty, DEG2RAD( transform->rotate.y ), 1 );
		MA_BuildAxisRotation( rotz, DEG2RAD( -transform->rotate.z ), 2 );
		MA_BuildScale(
			scale, transform->scale.x, transform->scale.y, transform->scale.z );

		// Apply the transformation to each vert
		for ( idVec3 &vertex : mesh.vertexes ) {
			vertex = scale * vertex;

			vertex = rotx * vertex;
			vertex = rotz * vertex;
			vertex = roty * vertex;

			vertex += transform->translate;
		}
	}
}

/*
=================
idMAParser::Parse
=================
*/
std::unique_ptr<maModel_t> idMAParser::Parse() {
	model = std::make_unique<maModel_t>();

	idToken token;
	while ( parser.ReadToken( &token ) ) {
		if ( !token.Icmp( "createNode" ) ) {
			ParseCreateNode();
		} else if ( !token.Icmp( "connectAttr" ) ) {
			ParseConnectAttr();
		}
	}

	// The materials are only connected at the end of the file
	for ( size_t i = 0; i < meshNodes.size(); i++ ) {
		maObject_t &object = model->objects[i];

		object.materialRef = AddMaterial( meshNodes[i].materialName );
		ApplyTransformation( object.mesh, meshNodes[i].transform );
	}

	return std::move( model );
}

/*
=================
MA_Load
=================
*/
std::unique_ptr<maModel_t> MA_Load( const char *fileName ) {
	char     *buf;
	ID_TIME_T timeStamp;
	const int length =
		fileSystem->ReadFile( fileName, (void **)&buf, &timeStamp );
	if ( !buf ) {
		return nullptr;
	}

	std::unique_ptr<maModel_t> ma;
	try {
		ma = idMAParser( buf, length, fileName ).Parse();
		ma->timeStamp = timeStamp;
	} catch ( const idException &e ) {
		common->Warning( "Maya file '%s': %s", fileName, e.error );
	}

	fileSystem->FreeFile( buf );

	return ma;
}
