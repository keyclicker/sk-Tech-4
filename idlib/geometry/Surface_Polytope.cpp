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

#include "../precompiled.h"

#define POLYTOPE_VERTEX_EPSILON 0.1f

/*
====================
idSurface_Polytope::FromPlanes
====================
*/
void idSurface_Polytope::FromPlanes(
	const idPlane *planes, const int numPlanes ) {
	int            i, j, k, *windingVerts;
	idFixedWinding w;
	idDrawVert     newVert;

	windingVerts = (int *)_alloca( MAX_POINTS_ON_WINDING * sizeof( int ) );
	memset( &newVert, 0, sizeof( newVert ) );

	for ( i = 0; i < numPlanes; i++ ) {
		w.BaseForPlane( planes[i] );

		for ( j = 0; j < numPlanes; j++ ) {
			if ( j == i ) {
				continue;
			}
			if ( !w.ClipInPlace( -planes[j], ON_EPSILON, true ) ) {
				break;
			}
		}
		if ( !w.GetNumPoints() ) {
			continue;
		}

		for ( j = 0; j < w.GetNumPoints(); j++ ) {
			for ( k = 0; k < verts.Num(); k++ ) {
				if ( verts[k].xyz.Compare(
						 w[j].ToVec3(), POLYTOPE_VERTEX_EPSILON ) ) {
					break;
				}
			}
			if ( k >= verts.Num() ) {
				newVert.xyz = w[j].ToVec3();
				k = verts.Append( newVert );
			}
			windingVerts[j] = k;
		}

		for ( j = 2; j < w.GetNumPoints(); j++ ) {
			indexes.Append( windingVerts[0] );
			indexes.Append( windingVerts[j - 1] );
			indexes.Append( windingVerts[j] );
		}
	}

	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupTetrahedron
====================
*/
void idSurface_Polytope::SetupTetrahedron( const idBounds &bounds ) {
	idVec3 center, scale;
	float  c1, c2, c3;

	c1 = 0.4714045207f;
	c2 = 0.8164965809f;
	c3 = -0.3333333333f;

	center = bounds.GetCenter();
	scale = bounds[1] - center;

	verts.SetNum( 4 );
	verts[0].xyz = center + idVec3( 0.0f, 0.0f, scale.z );
	verts[1].xyz = center + idVec3( 2.0f * c1 * scale.x, 0.0f, c3 * scale.z );
	verts[2].xyz = center + idVec3( -c1 * scale.x, c2 * scale.y, c3 * scale.z );
	verts[3].xyz =
		center + idVec3( -c1 * scale.x, -c2 * scale.y, c3 * scale.z );

	indexes.SetNum( 4 * 3 );
	indexes[0 * 3 + 0] = 0;
	indexes[0 * 3 + 1] = 1;
	indexes[0 * 3 + 2] = 2;
	indexes[1 * 3 + 0] = 0;
	indexes[1 * 3 + 1] = 2;
	indexes[1 * 3 + 2] = 3;
	indexes[2 * 3 + 0] = 0;
	indexes[2 * 3 + 1] = 3;
	indexes[2 * 3 + 2] = 1;
	indexes[3 * 3 + 0] = 1;
	indexes[3 * 3 + 1] = 3;
	indexes[3 * 3 + 2] = 2;

	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupHexahedron
====================
*/
void idSurface_Polytope::SetupHexahedron( const idBounds &bounds ) {
	idVec3 center, scale;

	center = bounds.GetCenter();
	scale = bounds[1] - center;

	verts.SetNum( 8 );
	verts[0].xyz = center + idVec3( -scale.x, -scale.y, -scale.z );
	verts[1].xyz = center + idVec3( scale.x, -scale.y, -scale.z );
	verts[2].xyz = center + idVec3( scale.x, scale.y, -scale.z );
	verts[3].xyz = center + idVec3( -scale.x, scale.y, -scale.z );
	verts[4].xyz = center + idVec3( -scale.x, -scale.y, scale.z );
	verts[5].xyz = center + idVec3( scale.x, -scale.y, scale.z );
	verts[6].xyz = center + idVec3( scale.x, scale.y, scale.z );
	verts[7].xyz = center + idVec3( -scale.x, scale.y, scale.z );

	indexes.SetNum( 12 * 3 );
	indexes[0 * 3 + 0] = 0;
	indexes[0 * 3 + 1] = 3;
	indexes[0 * 3 + 2] = 2;
	indexes[1 * 3 + 0] = 0;
	indexes[1 * 3 + 1] = 2;
	indexes[1 * 3 + 2] = 1;
	indexes[2 * 3 + 0] = 0;
	indexes[2 * 3 + 1] = 1;
	indexes[2 * 3 + 2] = 5;
	indexes[3 * 3 + 0] = 0;
	indexes[3 * 3 + 1] = 5;
	indexes[3 * 3 + 2] = 4;
	indexes[4 * 3 + 0] = 0;
	indexes[4 * 3 + 1] = 4;
	indexes[4 * 3 + 2] = 7;
	indexes[5 * 3 + 0] = 0;
	indexes[5 * 3 + 1] = 7;
	indexes[5 * 3 + 2] = 3;
	indexes[6 * 3 + 0] = 6;
	indexes[6 * 3 + 1] = 5;
	indexes[6 * 3 + 2] = 1;
	indexes[7 * 3 + 0] = 6;
	indexes[7 * 3 + 1] = 1;
	indexes[7 * 3 + 2] = 2;
	indexes[8 * 3 + 0] = 6;
	indexes[8 * 3 + 1] = 2;
	indexes[8 * 3 + 2] = 3;
	indexes[9 * 3 + 0] = 6;
	indexes[9 * 3 + 1] = 3;
	indexes[9 * 3 + 2] = 7;
	indexes[10 * 3 + 0] = 6;
	indexes[10 * 3 + 1] = 7;
	indexes[10 * 3 + 2] = 4;
	indexes[11 * 3 + 0] = 6;
	indexes[11 * 3 + 1] = 4;
	indexes[11 * 3 + 2] = 5;

	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupOctahedron
====================
*/
void idSurface_Polytope::SetupOctahedron( const idBounds &bounds ) {
	idVec3 center, scale;

	center = bounds.GetCenter();
	scale = bounds[1] - center;

	verts.SetNum( 6 );
	verts[0].xyz = center + idVec3( scale.x, 0.0f, 0.0f );
	verts[1].xyz = center + idVec3( -scale.x, 0.0f, 0.0f );
	verts[2].xyz = center + idVec3( 0.0f, scale.y, 0.0f );
	verts[3].xyz = center + idVec3( 0.0f, -scale.y, 0.0f );
	verts[4].xyz = center + idVec3( 0.0f, 0.0f, scale.z );
	verts[5].xyz = center + idVec3( 0.0f, 0.0f, -scale.z );

	indexes.SetNum( 8 * 3 );
	indexes[0 * 3 + 0] = 4;
	indexes[0 * 3 + 1] = 0;
	indexes[0 * 3 + 2] = 2;
	indexes[1 * 3 + 0] = 4;
	indexes[1 * 3 + 1] = 2;
	indexes[1 * 3 + 2] = 1;
	indexes[2 * 3 + 0] = 4;
	indexes[2 * 3 + 1] = 1;
	indexes[2 * 3 + 2] = 3;
	indexes[3 * 3 + 0] = 4;
	indexes[3 * 3 + 1] = 3;
	indexes[3 * 3 + 2] = 0;
	indexes[4 * 3 + 0] = 5;
	indexes[4 * 3 + 1] = 2;
	indexes[4 * 3 + 2] = 0;
	indexes[5 * 3 + 0] = 5;
	indexes[5 * 3 + 1] = 1;
	indexes[5 * 3 + 2] = 2;
	indexes[6 * 3 + 0] = 5;
	indexes[6 * 3 + 1] = 3;
	indexes[6 * 3 + 2] = 1;
	indexes[7 * 3 + 0] = 5;
	indexes[7 * 3 + 1] = 0;
	indexes[7 * 3 + 2] = 3;

	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::AddPolygon
====================
*/
void idSurface_Polytope::AddPolygon( const int *points, const int numPoints ) {
	for ( int i = 2; i < numPoints; i++ ) {
		indexes.Append( points[0] );
		indexes.Append( points[i - 1] );
		indexes.Append( points[i] );
	}
}

/*
====================
ScaledVert

  a point of a shape as large as the unit sphere, in the bounds
====================
*/
static idDrawVert ScaledVert(
	const idBounds &bounds, const float x, const float y, const float z ) {
	const idVec3 center = bounds.GetCenter();
	const idVec3 scale = bounds[1] - center;
	idDrawVert   vert;

	vert.Clear();
	vert.xyz = center + idVec3( x * scale.x, y * scale.y, z * scale.z );
	return vert;
}

/*
====================
idSurface_Polytope::SetupDodecahedron
====================
*/
void idSurface_Polytope::SetupDodecahedron( const idBounds &bounds ) {
	static constexpr float a = 0.577350269f; // sqrt( 1 / 3 )
	static constexpr float b = 0.356822090f; // sqrt( ( 3 - sqrt( 5 ) ) / 6 )
	static constexpr float c = 0.934172359f; // sqrt( ( 3 + sqrt( 5 ) ) / 6 )

	// a cube, and an edge on top of each side of it
	static constexpr float points[20][3] = {
		{ a, a, a },
		{ a, a, -a },
		{ a, -a, a },
		{ a, -a, -a },
		{ -a, a, a },
		{ -a, a, -a },
		{ -a, -a, a },
		{ -a, -a, -a },
		{ b, c, 0.0f },
		{ -b, c, 0.0f },
		{ b, -c, 0.0f },
		{ -b, -c, 0.0f },
		{ c, 0.0f, b },
		{ c, 0.0f, -b },
		{ -c, 0.0f, b },
		{ -c, 0.0f, -b },
		{ 0.0f, b, c },
		{ 0.0f, -b, c },
		{ 0.0f, b, -c },
		{ 0.0f, -b, -c },
	};
	static constexpr int polygons[12][5] = {
		{ 0, 8, 9, 4, 16 },
		{ 0, 12, 13, 1, 8 },
		{ 0, 16, 17, 2, 12 },
		{ 8, 1, 18, 5, 9 },
		{ 12, 2, 10, 3, 13 },
		{ 16, 4, 14, 6, 17 },
		{ 9, 5, 15, 14, 4 },
		{ 6, 11, 10, 2, 17 },
		{ 3, 19, 18, 1, 13 },
		{ 7, 15, 5, 18, 19 },
		{ 7, 11, 6, 14, 15 },
		{ 7, 19, 3, 10, 11 },
	};

	Clear();
	for ( const auto &point : points ) {
		verts.Append( ScaledVert( bounds, point[0], point[1], point[2] ) );
	}
	for ( const auto &polygon : polygons ) {
		AddPolygon( polygon, 5 );
	}
	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupIcosahedron
====================
*/
void idSurface_Polytope::SetupIcosahedron( const idBounds &bounds ) {
	static constexpr float a = 0.525731112f; // sqrt( ( 5 - sqrt( 5 ) ) / 10 )
	static constexpr float b = 0.850650808f; // sqrt( ( 5 + sqrt( 5 ) ) / 10 )

	static constexpr float points[12][3] = {
		{ -a, 0.0f, b },
		{ a, 0.0f, b },
		{ -a, 0.0f, -b },
		{ a, 0.0f, -b },
		{ 0.0f, b, a },
		{ 0.0f, b, -a },
		{ 0.0f, -b, a },
		{ 0.0f, -b, -a },
		{ b, a, 0.0f },
		{ -b, a, 0.0f },
		{ b, -a, 0.0f },
		{ -b, -a, 0.0f },
	};
	static constexpr int triangles[20][3] = {
		{ 0, 1, 4 },
		{ 0, 4, 9 },
		{ 9, 4, 5 },
		{ 4, 8, 5 },
		{ 4, 1, 8 },
		{ 8, 1, 10 },
		{ 8, 10, 3 },
		{ 5, 8, 3 },
		{ 5, 3, 2 },
		{ 2, 3, 7 },
		{ 7, 3, 10 },
		{ 7, 10, 6 },
		{ 7, 6, 11 },
		{ 11, 6, 0 },
		{ 0, 6, 1 },
		{ 6, 10, 1 },
		{ 9, 11, 0 },
		{ 9, 2, 11 },
		{ 9, 5, 2 },
		{ 7, 11, 2 },
	};

	Clear();
	for ( const auto &point : points ) {
		verts.Append( ScaledVert( bounds, point[0], point[1], point[2] ) );
	}
	for ( const auto &triangle : triangles ) {
		AddPolygon( triangle, 3 );
	}
	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupRing

  a circle of points, at z between -1 and 1
====================
*/
void idSurface_Polytope::SetupRing(
	const idBounds &bounds, const int numSides, float z ) {
	for ( int i = 0; i < numSides; i++ ) {
		float s, c;

		idMath::SinCos( idMath::TWO_PI * i / numSides, s, c );
		verts.Append( ScaledVert( bounds, c, s, z ) );
	}
}

/*
====================
idSurface_Polytope::SetupCylinder
====================
*/
void idSurface_Polytope::SetupCylinder(
	const idBounds &bounds, const int numSides ) {
	const int n = Max( numSides, 3 );

	Clear();
	SetupRing( bounds, n, -1.0f );
	SetupRing( bounds, n, 1.0f );

	for ( int i = 0; i < n; i++ ) {
		const int next = ( i + 1 ) % n;
		const int side[4] = { i, next, n + next, n + i };
		AddPolygon( side, 4 );
	}
	for ( int i = 2; i < n; i++ ) {
		const int bottom[3] = { 0, i, i - 1 };
		const int top[3] = { n, n + i - 1, n + i };
		AddPolygon( bottom, 3 );
		AddPolygon( top, 3 );
	}
	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SetupCone
====================
*/
void idSurface_Polytope::SetupCone(
	const idBounds &bounds, const int numSides ) {
	const int n = Max( numSides, 3 );

	Clear();
	SetupRing( bounds, n, -1.0f );
	verts.Append( ScaledVert( bounds, 0.0f, 0.0f, 1.0f ) );

	for ( int i = 0; i < n; i++ ) {
		const int side[3] = { i, ( i + 1 ) % n, n };
		AddPolygon( side, 3 );
	}
	for ( int i = 2; i < n; i++ ) {
		const int bottom[3] = { 0, i, i - 1 };
		AddPolygon( bottom, 3 );
	}
	GenerateEdgeIndexes();
}

/*
====================
idSurface_Polytope::SplitPolytope
====================
*/
int idSurface_Polytope::SplitPolytope( const idPlane &plane,
	const float epsilon, idSurface_Polytope **front,
	idSurface_Polytope **back ) const {
	const int size = ( indexes.Num() + 1 ) * sizeof( int );
	int *onPlaneEdges[2] = { (int *)_alloca( size ), (int *)_alloca( size ) };
	idSurface          *surfaces[2];
	idSurface_Polytope *polytopes[2] = { new idSurface_Polytope,
		new idSurface_Polytope };

	const int side = Split( plane, epsilon, &surfaces[0], &surfaces[1],
		onPlaneEdges[0], onPlaneEdges[1] );

	for ( int s = 0; s < 2; s++ ) {
		if ( surfaces[s] ) {
			polytopes[s]->SwapTriangles( *surfaces[s] );
			delete surfaces[s];
		}
	}

	*front = polytopes[0];
	*back = polytopes[1];

	if ( side != SIDE_CROSS ) {
		return side;
	}

	// add triangles to close off the front and back polytope
	for ( int s = 0; s < 2; s++ ) {
		idSurface_Polytope &surf = *polytopes[s];

		const auto edgePoint = [&]( int index, bool end ) {
			const int edgeNum = surf.edgeIndexes[onPlaneEdges[s][index]];
			return surf.edges[abs( edgeNum )].verts[( edgeNum < 0 ) != end];
		};

		// a fan around one of the points, against the direction of the edges
		const int hub = edgePoint( 0, false );
		for ( int i = 1; onPlaneEdges[s][i] >= 0; i++ ) {
			const int points[3] = { hub, edgePoint( i, true ),
				edgePoint( i, false ) };

			if ( points[1] != hub && points[2] != hub ) {
				surf.AddPolygon( points, 3 );
			}
		}

		surf.GenerateEdgeIndexes();
	}

	return side;
}
