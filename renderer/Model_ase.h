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

#include <memory>
#include <vector>

/*
==============================================================================

    ASE loader. (3D Studio Max ASCII Export)

==============================================================================
*/

struct aseFace_t {
	int    vertexNum[3];
	int    tVertexNum[3];
	int    cVertexNum[3]; // -1 without a color
	idVec3 vertexNormals[3];
};

struct aseMesh_t {
	// what the file says there is, the lists have what was really there
	int numVertexes = 0;
	int numTVertexes = 0;
	int numCVertexes = 0;
	int numFaces = 0;
	int numTVFaces = 0;

	// applied to normals
	idVec3 transform[3] = {
		idVec3( 1.0f, 0.0f, 0.0f ),
		idVec3( 0.0f, 1.0f, 0.0f ),
		idVec3( 0.0f, 0.0f, 1.0f ),
	};

	bool normalsParsed = false;

	std::vector<idVec3>    vertexes;
	std::vector<idVec2>    tvertexes;
	std::vector<idVec3>    cvertexes;
	std::vector<aseFace_t> faces;
};

struct aseMaterial_t {
	idStr name;

	// max lets you offset by material without changing texCoords
	float uOffset = 0.0f;
	float vOffset = 0.0f;

	// multiply tex coords by this
	float uTiling = 1.0f;
	float vTiling = 1.0f;

	float angle = 0.0f; // in clockwise radians
};

struct aseObject_t {
	int       materialRef = 0;
	aseMesh_t mesh;
};

struct aseModel_t {
	ID_TIME_T                  timeStamp = 0;
	std::vector<aseMaterial_t> materials;
	std::vector<aseObject_t>   objects;
};

// null, with a warning, when there is no such file or it is damaged
std::unique_ptr<aseModel_t> ASE_Load( const char *fileName );
