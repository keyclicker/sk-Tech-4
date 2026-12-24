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

    MA loader. (Maya Ascii Format)

==============================================================================
*/

struct maFace_t {
	int    edge[3];
	int    vertexNum[3];
	int    tVertexNum[3];
	int    vertexColors[3]; // negative without one
	idVec3 vertexNormals[3];
};

struct maMesh_t {
	std::vector<idVec3>   vertexes;
	std::vector<idVec2>   tvertexes;
	std::vector<idVec4>   colors;
	std::vector<maFace_t> faces;
	bool                  normalsParsed = false;
};

struct maMaterial_t {
	idStr name;
};

struct maObject_t {
	int      materialRef = -1;
	maMesh_t mesh;
};

struct maModel_t {
	ID_TIME_T                 timeStamp = 0;
	std::vector<maMaterial_t> materials;
	std::vector<maObject_t>   objects;
};

// null, with a warning, when there is no such file or it is damaged
std::unique_ptr<maModel_t> MA_Load( const char *fileName );
