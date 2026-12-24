#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <memory>

/*
==============================================================================

    Windings: convex polygons

    The map compilers are made of these cuts. A bit that changes here
    changes the .proc, .cm and .aas files of a map.

==============================================================================
*/

/*
================
AddWinding
================
*/
static void AddWinding( idTestDigest &digest, const idWinding &w ) {
	for ( int i = 0; i < w.GetNumPoints(); i++ ) {
		digest.Add( w[i] );
	}
}

/*
================
RandomPlane
================
*/
static idPlane RandomPlane( idRandom &random, float dist ) {
	idVec3 normal;

	for ( int i = 0; i < 3; i++ ) {
		normal[i] = random.CRandomFloat();
	}
	normal.Normalize();
	return idPlane( normal, random.CRandomFloat() * dist );
}

/*
================
Square

Of 128 units, on the floor, the front is up
================
*/
static idWinding Square() {
	static const idVec3 points[] = {
		idVec3( 0.0f, 0.0f, 0.0f ),
		idVec3( 0.0f, 128.0f, 0.0f ),
		idVec3( 128.0f, 128.0f, 0.0f ),
		idVec3( 128.0f, 0.0f, 0.0f ),
	};
	return idWinding( points, 4 );
}

TEST( geometry, Winding ) {
	const idWinding square = Square();
	idPlane         plane;
	idBounds        bounds;

	CHECK_EQ( square.GetArea(), 16384.0f );
	CHECK( square.GetCenter() == idVec3( 64.0f, 64.0f, 0.0f ) );
	CHECK_NEAR( square.GetRadius( square.GetCenter() ), 90.50967f, 1e-3f );
	square.GetPlane( plane );
	CHECK( plane == idPlane( 0.0f, 0.0f, 1.0f, 0.0f ) );
	square.GetBounds( bounds );
	CHECK( bounds == idBounds( vec3_origin, idVec3( 128.0f, 128.0f, 0.0f ) ) );
	CHECK( square.Check( false ) );
	CHECK( !square.IsTiny() );
	CHECK( !square.IsHuge() );

	const std::unique_ptr<idWinding> back( square.Reverse() );
	back->GetPlane( plane );
	CHECK_EQ( plane[2], -1.0f );
	CHECK( ( *back )[0].ToVec3() == square[3].ToVec3() );

	// all of the plane, as far as a map goes
	const idWinding huge( idPlane( 0.0f, 0.0f, 1.0f, -8.0f ) );
	CHECK_EQ( huge.GetNumPoints(), 4 );
	CHECK( huge.IsHuge() );
	huge.GetPlane( plane );
	CHECK( plane.Compare( idPlane( 0.0f, 0.0f, 1.0f, -8.0f ), 1e-4f ) );
}

TEST( geometry, WindingCopies ) {
	const idWinding      square = Square();
	const idFixedWinding fixed( square );
	idWinding            copy = square;
	idFixedWinding       same = fixed;

	CHECK_EQ( copy.GetArea(), square.GetArea() );
	CHECK_EQ( same.GetArea(), square.GetArea() );

	same.Clear();
	CHECK_EQ( fixed.GetNumPoints(), 4 );
	copy.Clear();
	CHECK_EQ( copy.GetNumPoints(), 0 );
	copy.AddPoint( vec3_origin );
	CHECK_EQ( copy.GetNumPoints(), 1 );
	CHECK_EQ( square.GetNumPoints(), 4 );
}

TEST( geometry, WindingSplit ) {
	const idWinding square = Square();
	idWinding      *front, *back;

	CHECK_EQ( square.Split(
				  idPlane( 1.0f, 0.0f, 0.0f, -32.0f ), 0.1f, &front, &back ),
		SIDE_CROSS );
	CHECK_EQ( front->GetArea(), 96.0f * 128.0f );
	CHECK_EQ( back->GetArea(), 32.0f * 128.0f );
	delete front;
	delete back;

	CHECK_EQ(
		square.Split( idPlane( 1.0f, 0.0f, 0.0f, 0.05f ), 0.1f, &front, &back ),
		SIDE_FRONT );
	CHECK_EQ( front->GetArea(), 16384.0f );
	CHECK( back == nullptr );
	delete front;

	// in the plane, with the normal of it: the front
	CHECK_EQ(
		square.Split( idPlane( 0.0f, 0.0f, 1.0f, 0.0f ), 0.1f, &front, &back ),
		SIDE_FRONT );
	CHECK( front != nullptr );
	CHECK( back == nullptr );
	delete front;
	delete back;

	CHECK_EQ(
		square.PlaneSide( idPlane( 0.0f, 0.0f, 1.0f, -8.0f ) ), SIDE_BACK );
	CHECK_EQ(
		square.PlaneDistance( idPlane( 0.0f, 0.0f, 1.0f, -8.0f ) ), -8.0f );
}

TEST( geometry, WindingCuts ) {
	idRandom     random( 1 );
	idTestDigest digest;
	int          numClipped = 0;

	for ( int i = 0; i < 200; i++ ) {
		const idPlane  base = RandomPlane( random, 100.0f );
		idWinding      w( base );
		idFixedWinding fixed( base );

		// what a brush does to one of its sides
		for ( int j = 0; j < 6; j++ ) {
			const idPlane  cut = RandomPlane( random, 200.0f );
			const float    area = w.GetArea();
			idWinding     *front, *back;
			idFixedWinding fixedBack;

			w.Split( cut, 0.01f, &front, &back );
			CHECK_NEAR( ( ( front ? front->GetArea() : 0.0f )
							+ ( back ? back->GetArea() : 0.0f ) )
					/ area,
				1.0f, 1e-2f );
			delete front;
			delete back;

			const int side = fixed.Split( &fixedBack, cut, 0.01f );
			if ( !w.ClipInPlace( cut, 0.01f ) ) {
				CHECK_EQ( side, SIDE_BACK );
				break;
			}
			AddWinding( digest, w );
			CHECK_EQ( fixed.GetNumPoints(), w.GetNumPoints() );
			CHECK( w.PlaneDistance( cut ) > -0.05f );
			numClipped++;
		}
	}
	CHECK_EQ( numClipped, 883 );
	CHECK_EQ( digest.Get(), 0x9725ec02 );
}

TEST( geometry, WindingPoints ) {
	const idPlane floor( 0.0f, 0.0f, 1.0f, 0.0f );
	idWinding     w = Square();

	// a point on an edge, once
	CHECK( w.InsertPointIfOnEdge( idVec3( 0.0f, 64.0f, 0.0f ), floor ) );
	CHECK( !w.InsertPointIfOnEdge( idVec3( 0.0f, 64.0f, 0.0f ), floor ) );
	CHECK( !w.InsertPointIfOnEdge( idVec3( 5.0f, 64.0f, 0.0f ), floor ) );
	CHECK_EQ( w.GetNumPoints(), 5 );
	CHECK( w[1].ToVec3() == idVec3( 0.0f, 64.0f, 0.0f ) );
	w.RemoveColinearPoints( floor.Normal() );
	CHECK_EQ( w.GetNumPoints(), 4 );

	w.InsertPoint( idVec3( 0.0f, 0.0f, 0.05f ), 1 );
	w.RemoveEqualPoints();
	CHECK_EQ( w.GetNumPoints(), 4 );

	// a hull grows by points outside
	w.AddToConvexHull( idVec3( 64.0f, 64.0f, 0.0f ), floor.Normal() );
	CHECK_EQ( w.GetNumPoints(), 4 );
	w.AddToConvexHull( idVec3( -64.0f, 64.0f, 0.0f ), floor.Normal() );
	CHECK_EQ( w.GetNumPoints(), 5 );
	CHECK_EQ( w.GetArea(), 16384.0f + 4096.0f );

	CHECK(
		w.PointInside( floor.Normal(), idVec3( -32.0f, 64.0f, 0.0f ), 0.1f ) );
	CHECK(
		!w.PointInside( floor.Normal(), idVec3( -32.0f, 0.0f, 0.0f ), 0.1f ) );
}

TEST( geometry, WindingLines ) {
	const idPlane   floor( 0.0f, 0.0f, 1.0f, 0.0f );
	const idVec3    up( 64.0f, 64.0f, 8.0f ), down( 64.0f, 64.0f, -8.0f );
	const idWinding square = Square();
	float           scale;

	CHECK( square.LineIntersection( floor, up, down ) );
	CHECK( square.LineIntersection( floor, down, up ) );
	CHECK( square.LineIntersection( floor, up, down, true ) );
	CHECK( !square.LineIntersection( floor, down, up, true ) );
	CHECK( !square.LineIntersection(
		floor, up, up + idVec3( 1.0f, 0.0f, 0.0f ) ) );
	CHECK( square.RayIntersection(
		floor, up, idVec3( 0.0f, 0.0f, -2.0f ), scale ) );
	CHECK_EQ( scale, 4.0f );
	CHECK( !square.RayIntersection(
		floor, up, idVec3( 10.0f, 0.0f, -1.0f ), scale ) );
}

TEST( geometry, WindingMerge ) {
	const idVec3    normal( 0.0f, 0.0f, 1.0f );
	const idWinding square = Square();
	idWinding       next = square;

	for ( int i = 0; i < 4; i++ ) {
		next[i].x += 128.0f;
	}

	// two squares side by side make one, in line points are gone
	const std::unique_ptr<idWinding> both( square.TryMerge( next, normal ) );
	CHECK( both != nullptr );
	if ( both ) {
		CHECK_EQ( both->GetNumPoints(), 4 );
		CHECK_EQ( both->GetArea(), 32768.0f );
	}

	// and are kept if somebody asks
	const std::unique_ptr<idWinding> kept(
		square.TryMerge( next, normal, true ) );
	CHECK( kept && kept->GetNumPoints() == 6 );

	next[2].y += 64.0f;
	next[1].y += 64.0f;
	CHECK( square.TryMerge( next, normal ) == nullptr );
}

TEST( geometry, Winding2D ) {
	idWinding2D w;

	// clockwise
	w.AddPoint( idVec2( 0.0f, 0.0f ) );
	w.AddPoint( idVec2( 0.0f, 10.0f ) );
	w.AddPoint( idVec2( 10.0f, 10.0f ) );
	w.AddPoint( idVec2( 10.0f, 0.0f ) );
	CHECK_EQ( w.GetArea(), 100.0f );
	CHECK( w.GetCenter() == idVec2( 5.0f, 5.0f ) );
	CHECK( w.PointInside( idVec2( 1.0f, 9.0f ), 0.0f ) );
	CHECK( !w.PointInside( idVec2( -1.0f, 9.0f ), 0.0f ) );
	CHECK( w.LineIntersection( idVec2( -1.0f, 5.0f ), idVec2( 1.0f, 5.0f ) ) );

	idVec2 bounds[2];
	w.GetBounds( bounds );
	CHECK( bounds[1] == idVec2( 10.0f, 10.0f ) );

	idWinding2D expanded = w;
	expanded.Expand( 2.0f );
	CHECK_NEAR( expanded.GetArea(), 196.0f, 1e-3f );
	const idVec2 box[2] = { idVec2( -1.0f, -1.0f ), idVec2( 1.0f, 1.0f ) };
	expanded = w;
	expanded.ExpandForAxialBox( box );
	expanded.GetBounds( bounds );
	CHECK( bounds[1] == idVec2( 11.0f, 11.0f ) );

	idWinding2D *front, *back;
	CHECK_EQ( w.Split( idVec3( 0.6f, 0.8f, -4.0f ), 0.1f, &front, &back ),
		SIDE_CROSS );
	CHECK_NEAR( front->GetArea(), 83.33333f, 1e-4f );
	CHECK_NEAR( back->GetArea(), 16.66667f, 1e-4f );
	delete front;
	delete back;

	// along an axis
	CHECK_EQ( w.Split( idVec3( 1.0f, 0.0f, -4.0f ), 0.1f, &front, &back ),
		SIDE_CROSS );
	CHECK_EQ( front->GetArea(), 60.0f );
	CHECK_EQ( back->GetArea(), 40.0f );
	delete front;
	delete back;
	idWinding2D clipped = w;
	CHECK( clipped.ClipInPlace( idVec3( 0.0f, -1.0f, 4.0f ) ) );
	CHECK_EQ( clipped.GetArea(), 40.0f );

	float scale1, scale2;
	int   edges[2];
	CHECK( w.RayIntersection(
		idVec2( -5.0f, 5.0f ), idVec2( 1.0f, 0.0f ), scale1, scale2, edges ) );
	CHECK_EQ( Min( scale1, scale2 ), 5.0f );
	CHECK_EQ( Max( scale1, scale2 ), 15.0f );
}

/*
==============================================================================

    Surfaces

==============================================================================
*/

/*
================
AddSurface

The texture coordinates and normals of polytopes are never set
================
*/
static void AddSurface(
	idTestDigest &digest, const idSurface &surface, bool onlyPoints = true ) {
	for ( int i = 0; i < surface.GetNumVertices(); i++ ) {
		digest.Add( surface[i].xyz );
		if ( !onlyPoints ) {
			digest.Add( surface[i].st ).Add( surface[i].normal );
		}
	}
	digest.Add( surface.GetIndexes(), surface.GetNumIndexes() );
}

TEST( geometry, Surface ) {
	idSurface_Polytope cube;
	const idBounds     bounds(
        idVec3( -8.0f, -8.0f, -8.0f ), idVec3( 8.0f, 8.0f, 8.0f ) );
	const idPlane plane( 0.0f, 0.0f, 1.0f, -4.0f );
	float         scale;

	cube.SetupHexahedron( bounds );
	CHECK_EQ( cube.GetNumVertices(), 8 );
	CHECK_EQ( cube.GetNumIndexes(), 36 );
	CHECK( cube.IsConnected() );
	CHECK( cube.IsClosed() );
	CHECK_EQ( cube.PlaneDistance( plane ), 0.0f );
	CHECK_EQ( cube.PlaneSide( plane ), SIDE_CROSS );
	CHECK( cube.RayIntersection(
		idVec3( 1.0f, 2.0f, 20.0f ), idVec3( 0.0f, 0.0f, -1.0f ), scale ) );
	CHECK_NEAR( scale, 12.0f, 1e-4f );
	CHECK( cube.LineIntersection(
		idVec3( 1.0f, 2.0f, 20.0f ), idVec3( 1.0f, 2.0f, 5.0f ) ) );
	CHECK( !cube.LineIntersection(
		idVec3( 1.0f, 2.0f, 20.0f ), idVec3( 1.0f, 2.0f, 9.0f ) ) );

	// from the inside, whatever is behind
	CHECK( cube.LineIntersection(
		idVec3( 1.0f, 2.0f, -7.0f ), idVec3( 1.0f, 2.0f, 9.0f ) ) );
	CHECK( !cube.LineIntersection(
		idVec3( 1.0f, 2.0f, -7.0f ), idVec3( 1.0f, 2.0f, 7.0f ) ) );

	idSurface   *front, *back;
	idTestDigest digest;
	CHECK_EQ( cube.Split( plane, 0.1f, &front, &back ), SIDE_CROSS );
	CHECK( !front->IsClosed() );
	AddSurface( digest, *front );
	AddSurface( digest, *back );
	delete front;
	delete back;

	idSurface clipped( cube );
	CHECK( clipped.ClipInPlace( plane ) );
	CHECK( clipped.PlaneDistance( plane ) >= 0.0f );
	AddSurface( digest, clipped );

	// two that do not touch
	idSurface two( cube );
	idSurface moved( cube );
	moved.TranslateSelf( idVec3( 100.0f, 0.0f, 0.0f ) );
	two += moved;
	CHECK_EQ( two.GetNumVertices(), 16 );
	CHECK( !two.IsConnected() );
	AddSurface( digest, two );
	CHECK_EQ( digest.Get(), 0xf22fbcbd );
}

/*
================
CheckPolytope
================
*/
static void CheckPolytope(
	const idSurface_Polytope &surface, int numVerts, int numTriangles ) {
	CHECK_EQ( surface.GetNumVertices(), numVerts );
	CHECK_EQ( surface.GetNumIndexes(), numTriangles * 3 );
	CHECK( surface.IsClosed() );
	CHECK( surface.IsPolytope() );

	// either way through the middle leaves two of them
	for ( const idVec3 &normal :
		{ idVec3( 0.0f, 0.0f, 1.0f ), idVec3( 0.6f, 0.0f, 0.8f ) } ) {
		idSurface_Polytope *front, *back;

		CHECK_EQ( surface.SplitPolytope(
					  idPlane( normal, 0.5f ), 0.1f, &front, &back ),
			SIDE_CROSS );
		CHECK( front->IsPolytope() );
		CHECK( back->IsPolytope() );
		delete front;
		delete back;
	}
}

TEST( geometry, Polytopes ) {
	const idBounds bounds(
		idVec3( -8.0f, -8.0f, -8.0f ), idVec3( 8.0f, 8.0f, 8.0f ) );
	idSurface_Polytope surface;

	surface.SetupTetrahedron( bounds );
	CheckPolytope( surface, 4, 4 );
	surface.SetupOctahedron( bounds );
	CheckPolytope( surface, 6, 8 );
	surface.SetupHexahedron( bounds );
	CheckPolytope( surface, 8, 12 );
	surface.SetupDodecahedron( bounds );
	CheckPolytope( surface, 20, 36 );
	surface.SetupIcosahedron( bounds );
	CheckPolytope( surface, 12, 20 );
	surface.SetupCylinder( bounds, 8 );
	CheckPolytope( surface, 16, 28 );
	surface.SetupCone( bounds, 8 );
	CheckPolytope( surface, 9, 14 );
}

/*
================
SetupPatch

An arch of 3 by 3, or two of them in a row
================
*/
static void SetupPatch( idSurface_Patch &patch, int width ) {
	patch.SetSize( width, 3 );
	for ( int i = 0; i < width * 3; i++ ) {
		const int x = i % width, y = i / width;

		patch[i].xyz.Set( x * 32.0f, y * 64.0f, x % 2 ? 48.0f : 0.0f );
		patch[i].st.Set( x / ( width - 1.0f ), y / 2.0f );
		patch[i].normal.Zero();
		patch[i].tangents[0].Zero();
		patch[i].tangents[1].Zero();
	}
}

// curves in maps. The collision map and the renderer both cut them
TEST( geometry, Patch ) {
	idTestDigest digest;

	for ( const int width : { 3, 5 } ) {
		for ( const bool normals : { false, true } ) {
			idSurface_Patch patch( width * 3, 9 );

			SetupPatch( patch, width );
			patch.Subdivide( 4.0f, 4.0f, 40.0f, normals );
			CHECK_EQ(
				patch.GetNumVertices(), patch.GetWidth() * patch.GetHeight() );
			CHECK_EQ( patch.GetNumIndexes(),
				( patch.GetWidth() - 1 ) * ( patch.GetHeight() - 1 ) * 6 );
			AddSurface( digest, patch, false );

			SetupPatch( patch, width );
			patch.SubdivideExplicit( 4, 2, normals );
			CHECK_EQ( patch.GetWidth(), ( width - 1 ) / 2 * 4 + 1 );
			CHECK_EQ( patch.GetHeight(), 3 );
			AddSurface( digest, patch, false );

			// the straight direction needs no points
			SetupPatch( patch, width );
			patch.SubdivideExplicit( 4, 4, normals, true );
			CHECK_EQ( patch.GetHeight(), 2 );
			AddSurface( digest, patch, false );
		}
	}
	CHECK_EQ( digest.Get(), 0x4b6739b0 );
}

TEST( geometry, SweptSpline ) {
	auto                 *spline = new idCurve_CatmullRomSpline<idVec4>;
	idSurface_SweptSpline surface;

	for ( int i = 0; i < 4; i++ ) {
		spline->AddValue( i * 100.0f, idVec4( i * 50.0f, 0.0f, 0.0f, i ) );
	}
	surface.SetSpline( spline );
	surface.SetSweptCircle( 10.0f );
	surface.Tessellate( 12, 8 );
	CHECK_EQ( surface.GetNumVertices(), 12 * 8 );

	// a pipe
	for ( int i = 0; i < surface.GetNumVertices(); i++ ) {
		const idVec3 &p = surface[i].xyz;
		CHECK_NEAR( idVec2( p.y, p.z ).Length(), 9.5f, 0.6f );
	}
}

/*
==============================================================================

    Trace models: what moves through the world

==============================================================================
*/

/*
================
AddTraceModel
================
*/
static void AddTraceModel( idTestDigest &digest, const idTraceModel &trm ) {
	digest.Add( trm.numVerts ).Add( trm.numEdges ).Add( trm.numPolys );
	digest.Add( trm.verts, trm.numVerts );
	for ( int i = 1; i <= trm.numEdges; i++ ) {
		digest.Add( trm.edges[i].v, 2 ).Add( trm.edges[i].normal );
	}
	for ( int i = 0; i < trm.numPolys; i++ ) {
		const traceModelPoly_t &poly = trm.polys[i];
		digest.Add( poly.normal ).Add( poly.dist ).Add( poly.bounds );
		digest.Add( poly.edges, poly.numEdges );
	}
	digest.Add( trm.offset ).Add( trm.bounds ).Add( trm.isConvex );
}

/*
================
CheckTraceModel

Every edge has two sides, every side looks away from the center
================
*/
static void CheckTraceModel( const idTraceModel &trm ) {
	CHECK_EQ( trm.numVerts - trm.numEdges + trm.numPolys, 2 );
	CHECK( trm.isConvex );

	int used[MAX_TRACEMODEL_EDGES + 1] = {};
	for ( int i = 0; i < trm.numPolys; i++ ) {
		const traceModelPoly_t &poly = trm.polys[i];

		CHECK( poly.normal * trm.bounds.GetCenter() < poly.dist );
		for ( int j = 0; j < poly.numEdges; j++ ) {
			const int     edge = poly.edges[j];
			const idVec3 &v = trm.verts[trm.edges[abs( edge )].v[edge < 0]];

			used[abs( edge )] += edge > 0 ? 1 : 16;
			CHECK_NEAR( poly.normal * v, poly.dist, 1e-3f );
		}
	}
	for ( int i = 1; i <= trm.numEdges; i++ ) {
		CHECK_EQ( used[i], 17 );
	}
}

TEST( geometry, TraceModels ) {
	const idBounds bounds(
		idVec3( -16.0f, -16.0f, 0.0f ), idVec3( 16.0f, 16.0f, 74.0f ) );
	idTestDigest digest;
	idTraceModel trm;

	const auto check = [&]( int numVerts, int numPolys ) {
		CHECK_EQ( trm.numVerts, numVerts );
		CHECK_EQ( trm.numPolys, numPolys );
		CheckTraceModel( trm );
	};

	trm.SetupBox( bounds );
	check( 8, 6 );
	AddTraceModel( digest, trm );
	trm.SetupBox( 32.0f );
	check( 8, 6 );
	AddTraceModel( digest, trm );
	trm.SetupOctahedron( bounds );
	check( 6, 8 );
	AddTraceModel( digest, trm );
	trm.SetupDodecahedron( 32.0f );
	check( 20, 12 );
	AddTraceModel( digest, trm );
	trm.SetupBone( 40.0f, 8.0f );
	check( 5, 6 );
	AddTraceModel( digest, trm );
	CHECK_EQ( digest.Get(), 0x20504f08 );

	// round ones go through sin
	trm.SetupCylinder( bounds, 8 );
	check( 16, 10 );
	trm.SetupCone( bounds, 8 );
	check( 9, 9 );
	trm.SetupCylinder( 74.0f, 32.0f, 3 );
	check( 6, 5 );
}

TEST( geometry, TraceModelMoves ) {
	const idMat3 turn( 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f );
	idTraceModel trm( idBounds( vec3_origin, idVec3( 8.0f, 16.0f, 32.0f ) ) );
	idTraceModel same = trm;

	trm.Translate( idVec3( 10.0f, 0.0f, 0.0f ) );
	CHECK( trm != same );
	CHECK( trm.bounds[0] == idVec3( 10.0f, 0.0f, 0.0f ) );
	CheckTraceModel( trm );
	trm.Translate( idVec3( -10.0f, 0.0f, 0.0f ) );
	CHECK( trm == same );

	trm.Rotate( turn );
	CHECK( trm.bounds
		== idBounds(
			idVec3( -16.0f, 0.0f, 0.0f ), idVec3( 0.0f, 8.0f, 32.0f ) ) );
	CheckTraceModel( trm );
	CHECK_EQ( trm.GetPolygonArea( 0 ), 8.0f * 16.0f );

	idVec3 triangle[] = {
		idVec3( 0.0f, 0.0f, 0.0f ),
		idVec3( 0.0f, 8.0f, 0.0f ),
		idVec3( 8.0f, 0.0f, 0.0f ),
	};
	trm.SetupPolygon( triangle, 3 );
	CHECK_EQ( trm.type, TRM_POLYGON );
	CHECK_EQ( trm.numPolys, 2 );
	CHECK_EQ( trm.GetPolygonArea( 0 ), 32.0f );
	CHECK( trm.polys[0].normal == -trm.polys[1].normal );
}

TEST( geometry, Silhouettes ) {
	const idTraceModel box( idBounds( vec3_origin ).Expand( 8.0f ) );
	int                edges[MAX_TRACEMODEL_EDGES];

	CHECK_EQ(
		box.GetProjectionSilhouetteEdges( idVec3( 0.0f, 0.0f, 50.0f ), edges ),
		4 );
	CHECK_EQ( box.GetProjectionSilhouetteEdges(
				  idVec3( 50.0f, 50.0f, 50.0f ), edges ),
		6 );
	CHECK_EQ( box.GetParallelProjectionSilhouetteEdges(
				  idVec3( 0.0f, 0.0f, -1.0f ), edges ),
		4 );
	CHECK_EQ( box.GetParallelProjectionSilhouetteEdges(
				  idVec3( 0.5f, 0.5f, -0.7f ), edges ),
		6 );
}

// how heavy a crate is and how it turns: the start of all the physics
TEST( geometry, MassProperties ) {
	idTraceModel trm( idBounds( vec3_origin, idVec3( 2.0f, 4.0f, 6.0f ) ) );
	idTestDigest digest;
	float        mass;
	idVec3       center;
	idMat3       inertia;

	trm.GetMassProperties( 0.5f, mass, center, inertia );
	CHECK_NEAR( mass, 24.0f, 1e-4f );
	CHECK( center.Compare( idVec3( 1.0f, 2.0f, 3.0f ), 1e-4f ) );
	CHECK_NEAR( inertia[0][0], 24.0f / 12.0f * ( 16.0f + 36.0f ), 1e-2f );
	CHECK_NEAR( inertia[1][1], 24.0f / 12.0f * ( 4.0f + 36.0f ), 1e-2f );
	CHECK_NEAR( inertia[2][2], 24.0f / 12.0f * ( 4.0f + 16.0f ), 1e-2f );
	CHECK_NEAR( inertia[0][1], 0.0f, 1e-2f );
	digest.Add( mass ).Add( center ).Add( inertia );

	trm.SetupBone( 40.0f, 8.0f );
	trm.GetMassProperties( 1.0f, mass, center, inertia );
	CHECK( center.Compare( vec3_origin, 1e-3f ) );
	CHECK( inertia.IsSymmetric( 1e-2f ) );
	digest.Add( mass ).Add( center ).Add( inertia );

	// a polygon gets a thickness of one unit first
	idVec3 square[] = {
		idVec3( 0.0f, 0.0f, 0.0f ),
		idVec3( 0.0f, 8.0f, 0.0f ),
		idVec3( 8.0f, 8.0f, 0.0f ),
		idVec3( 8.0f, 0.0f, 0.0f ),
	};
	trm.SetupPolygon( square, 4 );
	trm.GetMassProperties( 1.0f, mass, center, inertia );
	CHECK_NEAR( mass, 64.0f, 1e-2f );
	digest.Add( mass ).Add( center ).Add( inertia );
	CHECK_EQ( digest.Get(), 0x68aea351 );
}

/*
==============================================================================

    Vertices and joints

==============================================================================
*/

TEST( geometry, DrawVert ) {
	idDrawVert a, b, half;

	CHECK_EQ( sizeof( idDrawVert ), 60 );
	CHECK_EQ( offsetof( idDrawVert, color ), 56 );

	a.Clear();
	b.Clear();
	a.xyz.Set( 0.0f, 0.0f, 0.0f );
	b.xyz.Set( 10.0f, 20.0f, 30.0f );
	b.st.Set( 1.0f, 0.5f );
	b.normal.Set( 0.0f, 0.0f, 2.0f );
	a.SetColor( 0x00204060 );
	b.SetColor( 0xff8060a1 );
	half.Clear();

	half.Lerp( a, b, 0.5f );
	CHECK( half.xyz == idVec3( 5.0f, 10.0f, 15.0f ) );
	CHECK( half.normal == vec3_origin );
	half.LerpAll( a, b, 0.5f );
	CHECK( half.normal == idVec3( 0.0f, 0.0f, 1.0f ) );
	CHECK_EQ( half.GetColor(), 0x7f505080u );
	CHECK_EQ( half[4], 0.25f );

	b.Normalize();
	CHECK_NEAR( b.normal.z, 1.0f, 1e-6f );
}

TEST( geometry, JointMat ) {
	const idQuat q = idQuat( 0.1f, 0.2f, 0.3f, 0.4f ).Normalize();
	const idVec3 t( 1.0f, 2.0f, 3.0f ), v( 4.0f, 5.0f, 6.0f );
	idJointMat   m, n;

	m.SetRotation( q.ToMat3() );
	m.SetTranslation( t );

	// 3 rows of 4, the translation is the last column
	CHECK_EQ( m.ToFloatPtr()[7], 2.0f );
	CHECK( m.ToVec3() == t );
	CHECK( m.ToMat3() == q.ToMat3() );

	// a vector of 3 turns, one of 4 with a one at the end moves too
	CHECK( ( m * v ).Compare( v * q.ToMat3(), 1e-5f ) );
	CHECK( ( m * idVec4( 4.0f, 5.0f, 6.0f, 1.0f ) )
			.Compare( v * q.ToMat3() + t, 1e-5f ) );

	n = m;
	n *= m;
	n /= m;
	CHECK( n.Compare( m, 1e-5f ) );
	CHECK( m.ToJointQuat().q.Compare( q, 1e-5f ) );
	CHECK( m.ToJointQuat().t == t );
}
