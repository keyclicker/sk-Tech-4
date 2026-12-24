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

    LWO loader. (LightWave Object, 5.x and later)

    Only what the engine makes use of. Axes are the ones of LightWave.

==============================================================================
*/

struct lwoSurface_t {
	idStr  name;
	idVec3 color = idVec3( 0.78431f, 0.78431f, 0.78431f );
	float  smooth = 0.0f; // the largest angle that is smoothed over
};

// what a point has, unless the vertex of a polygon overrides it
struct lwoAttributes_t {
	int   texCoord = -1; // -1 for none
	bool  hasColor = false;
	float color[4] = {};
};

struct lwoPoint_t {
	float           pos[3];
	lwoAttributes_t attributes;
};

struct lwoVertex_t {
	int             point;
	float           normal[3];
	lwoAttributes_t attributes;
};

struct lwoPolygon_t {
	int   firstVertex;
	int   numVertexes;
	int   surface;
	int   smoothGroup;
	float normal[3];
};

struct lwoModel_t {
	ID_TIME_T                 timeStamp = 0;
	std::vector<lwoSurface_t> surfaces;
	std::vector<lwoPoint_t>   points;
	std::vector<lwoVertex_t>  vertexes;
	std::vector<lwoPolygon_t> polygons;
	std::vector<idVec2>       texCoords;
};

// null, with a warning, when there is no such file or it is damaged
std::unique_ptr<lwoModel_t> LWO_Load( const char *fileName );
