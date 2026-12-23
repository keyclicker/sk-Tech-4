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

#pragma once

/*
==============================================================================

    MA loader. (Maya Ascii Format)

==============================================================================
*/

struct maNodeHeader_t {
	char name[128];
	char parent[128];
};

struct maAttribHeader_t {
	char name[128];
	int  size;
};

struct maTransform_t {
	idVec3         translate;
	idVec3         rotate;
	idVec3         scale;
	maTransform_t *parent;
};

struct maFace_t {
	int    edge[3];
	int    vertexNum[3];
	int    tVertexNum[3];
	int    vertexColors[3];
	idVec3 vertexNormals[3];
};

struct maMesh_t {
	// Transform to be applied
	maTransform_t *transform;

	// Verts
	int     numVertexes;
	idVec3 *vertexes;
	int     numVertTransforms;
	idVec4 *vertTransforms;
	int     nextVertTransformIndex;

	// Texture Coordinates
	int     numTVertexes;
	idVec2 *tvertexes;

	// Edges
	int     numEdges;
	idVec3 *edges;

	// Colors
	int   numColors;
	byte *colors;

	// Faces
	int       numFaces;
	maFace_t *faces;

	// Normals
	int     numNormals;
	idVec3 *normals;
	bool    normalsParsed;
	int     nextNormal;
};

struct maMaterial_t {
	char  name[128];
	float uOffset,
		vOffset; // max lets you offset by material without changing texCoords
	float uTiling, vTiling; // multiply tex coords by this
	float angle;            // in clockwise radians
};

struct maObject_t {
	char name[128];
	int  materialRef;
	char materialName[128];

	maMesh_t mesh;
};

struct maFileNode_t {
	char name[128];
	char path[1024];
};

struct maMaterialNode_t {
	char name[128];

	maMaterialNode_t *child;
	maFileNode_t     *file;
};

struct maModel_t {
	ID_TIME_T                    timeStamp;
	idList<maMaterial_t *>       materials;
	idList<maObject_t *>         objects;
	idHashTable<maTransform_t *> transforms;

	// Material Resolution
	idHashTable<maFileNode_t *>     fileNodes;
	idHashTable<maMaterialNode_t *> materialNodes;
};

maModel_t *MA_Load( const char *fileName );
void MA_Free( maModel_t *ma );
