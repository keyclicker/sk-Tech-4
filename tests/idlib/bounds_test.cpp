#include "../../idlib/precompiled.h"

#include "../Test.h"

/*
==============================================================================

    Bounding volumes

    What a volume says about points, lines and other volumes is checked with
    points inside it, and all the answers together are pinned. Rotations are
    made without sin, so there is nothing that a compiler could change.

==============================================================================
*/

/*
================
RandomVec3
================
*/
static idVec3 RandomVec3( idRandom &random, float scale ) {
	idVec3 v;

	for ( int i = 0; i < 3; i++ ) {
		v[i] = random.CRandomFloat() * scale;
	}
	return v;
}

/*
================
RandomExtents
================
*/
static idVec3 RandomExtents( idRandom &random ) {
	idVec3 v;

	for ( int i = 0; i < 3; i++ ) {
		v[i] = 1.0f + random.RandomFloat() * 10.0f;
	}
	return v;
}

/*
================
RandomAxis
================
*/
static idMat3 RandomAxis( idRandom &random ) {
	idQuat q;

	for ( int i = 0; i < 4; i++ ) {
		q[i] = random.CRandomFloat();
	}
	return q.Normalize().ToMat3();
}

/*
================
RandomBounds
================
*/
static idBounds RandomBounds( idRandom &random ) {
	const idVec3 center = RandomVec3( random, 20.0f );
	const idVec3 extents = RandomExtents( random );

	return idBounds( center - extents, center + extents );
}

/*
================
RandomBox
================
*/
static idBox RandomBox( idRandom &random ) {
	const idVec3 center = RandomVec3( random, 20.0f );
	const idVec3 extents = RandomExtents( random );

	return idBox( center, extents, RandomAxis( random ) );
}

/*
================
RandomFrustum
================
*/
static idFrustum RandomFrustum( idRandom &random ) {
	const idVec3 extents = RandomExtents( random );
	idFrustum    frustum;

	frustum.SetOrigin( RandomVec3( random, 20.0f ) );
	frustum.SetAxis( RandomAxis( random ) );
	frustum.SetSize( extents.x, extents.x + 20.0f, extents.y, extents.z );
	return frustum;
}

/*
================
ForPointsInside

Calls with points on a grid in a body that is given by its 8 corners, in the
order all the volumes have
================
*/
template<typename type>
static void ForPointsInside( const idVec3 points[8], type Call ) {
	for ( int i = 0; i < 125; i++ ) {
		const float x = 0.02f + 0.24f * ( i % 5 );
		const float y = 0.02f + 0.24f * ( i / 5 % 5 );
		const float z = 0.02f + 0.24f * ( i / 25 );
		const auto  lerp = []( const idVec3 &a, const idVec3 &b, float f ) {
            return a + ( b - a ) * f;
		};
		Call( lerp( lerp( lerp( points[0], points[1], x ),
						lerp( points[3], points[2], x ), y ),
			lerp( lerp( points[4], points[5], x ),
				lerp( points[7], points[6], x ), y ),
			z ) );
	}
}

TEST( bounds, Bounds ) {
	idBounds bounds(
		idVec3( -1.0f, -2.0f, -3.0f ), idVec3( 5.0f, 4.0f, 3.0f ) );

	CHECK_EQ( bounds.GetVolume(), 216.0f );
	CHECK( bounds.GetCenter() == idVec3( 2.0f, 1.0f, 0.0f ) );
	CHECK_NEAR( bounds.GetRadius(), idMath::Sqrt( 50.0f ), 1e-5f );
	CHECK_NEAR(
		bounds.GetRadius( bounds.GetCenter() ), idMath::Sqrt( 27.0f ), 1e-5f );

	// the sides are inside
	CHECK( bounds.ContainsPoint( idVec3( 5.0f, 4.0f, 3.0f ) ) );
	CHECK( !bounds.ContainsPoint( idVec3( 5.001f, 4.0f, 3.0f ) ) );
	CHECK( bounds.IntersectsBounds( bounds + idVec3( 6.0f, 0.0f, 0.0f ) ) );
	CHECK( !bounds.IntersectsBounds( bounds + idVec3( 6.1f, 0.0f, 0.0f ) ) );

	CHECK( !bounds.AddPoint( vec3_origin ) );
	CHECK( bounds.AddPoint( idVec3( 0.0f, 0.0f, 10.0f ) ) );
	CHECK_EQ( bounds[1].z, 10.0f );
	CHECK( bounds.Expand( 1.0f )[0] == idVec3( -2.0f, -3.0f, -4.0f ) );

	bounds.Clear();
	CHECK( bounds.IsCleared() );
	CHECK_EQ( bounds.GetVolume(), 0.0f );
	CHECK( !bounds.ContainsPoint( vec3_origin ) );

	const idPlane  plane( 0.0f, 0.0f, 1.0f, -5.0f );
	const idBounds unit = idBounds( vec3_origin ).Expand( 1.0f );
	CHECK_EQ( unit.PlaneDistance( plane ), -4.0f );
	CHECK_EQ( unit.PlaneSide( plane ), PLANESIDE_BACK );
	CHECK_EQ(
		unit.PlaneSide( idPlane( 0.0f, 0.0f, 1.0f, 0.5f ) ), PLANESIDE_CROSS );
}

TEST( bounds, BoundsLines ) {
	const idBounds unit = idBounds( vec3_origin ).Expand( 1.0f );
	float          scale;

	CHECK( unit.LineIntersection(
		idVec3( -5.0f, 0.0f, 0.0f ), idVec3( 5.0f, 0.5f, 0.0f ) ) );
	CHECK( !unit.LineIntersection(
		idVec3( -5.0f, 0.0f, 0.0f ), idVec3( -2.0f, 0.0f, 0.0f ) ) );

	CHECK( unit.RayIntersection(
		idVec3( -5.0f, 0.0f, 0.0f ), idVec3( 2.0f, 0.0f, 0.0f ), scale ) );
	CHECK_EQ( scale, 2.0f );
	CHECK( unit.RayIntersection(
		vec3_origin, idVec3( 2.0f, 0.0f, 0.0f ), scale ) );
	CHECK_EQ( scale, 0.0f );

	// a ray has two ends
	CHECK( unit.RayIntersection(
		idVec3( 5.0f, 0.0f, 0.0f ), idVec3( 2.0f, 0.0f, 0.0f ), scale ) );
	CHECK_EQ( scale, -2.0f );
}

TEST( bounds, BoundsMoves ) {
	idRandom     random( 1 );
	idTestDigest digest;

	for ( int i = 0; i < 100; i++ ) {
		const idBounds   from = RandomBounds( random );
		const idVec3     origin = RandomVec3( random, 20.0f );
		const idVec3     move = RandomVec3( random, 20.0f );
		const idMat3     axis = RandomAxis( random );
		const idRotation rotation( origin, axis[1], move.x * 5.0f );
		idBounds         to;

		to.FromTransformedBounds( from, origin, axis );
		digest.Add( to );
		idVec3 points[8];
		from.ToPoints( points );
		for ( const idVec3 &point : points ) {
			CHECK( to.Expand( 1e-3f ).ContainsPoint( origin + point * axis ) );
		}

		to.FromBoundsTranslation( from, origin, axis, move );
		digest.Add( to );
		for ( const idVec3 &point : points ) {
			const idVec3 start = origin + point * axis;
			CHECK( to.Expand( 1e-3f ).ContainsPoint( start ) );
			CHECK( to.Expand( 1e-3f ).ContainsPoint( start + move ) );
		}

		// these two go through sin
		to.FromBoundsRotation( from, origin, axis, rotation );
		for ( const idVec3 &point : points ) {
			const idVec3 start = origin + point * axis;
			idRotation   half = rotation;
			half.Scale( 0.5f );
			CHECK( to.Expand( 1e-2f ).ContainsPoint( start ) );
			CHECK( to.Expand( 1e-2f ).ContainsPoint( rotation * start ) );
			CHECK( to.Expand( 1e-2f ).ContainsPoint( half * start ) );
		}
		to.FromPointRotation( points[0], rotation );
		CHECK( to.Expand( 1e-2f ).ContainsPoint( rotation * points[0] ) );

		float min, max;
		from.AxisProjection( axis[0], min, max );
		digest.Add( min ).Add( max );
	}
	CHECK_EQ( digest.Get(), 0x43f24deb );
}

TEST( bounds, Sphere ) {
	idSphere sphere( idVec3( 0.0f, 0.0f, 10.0f ), 2.0f );
	float    scale1, scale2;

	CHECK( sphere.ContainsPoint( idVec3( 0.0f, 0.0f, 12.0f ) ) );
	CHECK( !sphere.ContainsPoint( idVec3( 0.0f, 0.0f, 12.01f ) ) );
	CHECK( sphere.IntersectsSphere( sphere + idVec3( 4.0f, 0.0f, 0.0f ) ) );
	CHECK( !sphere.IntersectsSphere( sphere + idVec3( 4.1f, 0.0f, 0.0f ) ) );
	CHECK_EQ( sphere.PlaneDistance( idPlane( 0.0f, 0.0f, 1.0f, 0.0f ) ), 8.0f );

	CHECK( sphere.LineIntersection( vec3_origin, idVec3( 0.0f, 0.0f, 9.0f ) ) );
	CHECK(
		!sphere.LineIntersection( vec3_origin, idVec3( 0.0f, 0.0f, 7.0f ) ) );
	CHECK( sphere.RayIntersection(
		vec3_origin, idVec3( 0.0f, 0.0f, 1.0f ), scale1, scale2 ) );
	CHECK_NEAR( Min( scale1, scale2 ), 8.0f, 1e-4f );
	CHECK_NEAR( Max( scale1, scale2 ), 12.0f, 1e-4f );

	CHECK( sphere.AddPoint( idVec3( 0.0f, 0.0f, 22.0f ) ) );
	CHECK( sphere.Compare(
		idSphere( idVec3( 0.0f, 0.0f, 15.0f ), 7.0f ), 1e-4f ) );
	CHECK( !sphere.AddPoint( idVec3( 0.0f, 0.0f, 9.0f ) ) );

	sphere.Clear();
	CHECK( sphere.IsCleared() );
	CHECK( sphere.AddPoint( vec3_origin ) );
	CHECK( !sphere.IsCleared() );

	// spheres that touch, are inside or around
	const idVec3 x( 1.0f, 0.0f, 0.0f );
	sphere = idSphere( vec3_origin, 2.0f );
	CHECK( sphere.AddSphere( idSphere( x * 3.0f, 3.0f ) ) );
	CHECK( sphere.Compare( idSphere( x * 2.0f, 4.0f ), 1e-5f ) );
	CHECK( !sphere.AddSphere( idSphere( x, 2.0f ) ) );
	CHECK( sphere.AddSphere( idSphere( x, 9.0f ) ) );
	CHECK( sphere == idSphere( x, 9.0f ) );

	sphere.FromPointTranslation( vec3_origin, x * 4.0f );
	CHECK( sphere.Compare( idSphere( x * 2.0f, 2.0f ), 1e-5f ) );
}

/*
==============================================================================

    Boxes

==============================================================================
*/

TEST( bounds, Box ) {
	idRandom     random( 2 );
	idTestDigest digest;
	int          numHit = 0;

	for ( int i = 0; i < 300; i++ ) {
		const idBox a = RandomBox( random ), b = RandomBox( random );
		const bool  intersects = a.IntersectsBox( b );
		idVec3      points[8];

		a.ToPoints( points );
		digest.Add( points, 8 ).Add( intersects );
		numHit += intersects;

		ForPointsInside( points, [&]( const idVec3 &point ) {
			CHECK( a.ContainsPoint( point ) );
			CHECK( a.ToSphere().ContainsPoint( point ) );
			if ( b.ContainsPoint( point ) ) {
				CHECK( intersects );
			}
		} );

		// a line and a ray through both, or not
		const idVec3 start = a.GetCenter(), end = b.GetCenter();
		const idVec3 far = start + RandomVec3( random, 40.0f );
		float        scale1 = 0.0f, scale2 = 0.0f;
		CHECK( b.LineIntersection( start, end ) );
		digest.Add( b.LineIntersection( start, far ) );
		digest.Add( b.RayIntersection( start, far - start, scale1, scale2 ) );
		digest.Add( scale1 ).Add( scale2 );

		float min, max;
		a.AxisProjection( b.GetAxis()[0], min, max );
		digest.Add( min ).Add( max );
		digest.Add( a.PlaneDistance( idPlane( b.GetAxis()[1], 3.0f ) ) );

		idVec3    silhouette[6];
		const int numVerts = a.GetProjectionSilhouetteVerts( end, silhouette );
		CHECK( a.ContainsPoint( end ) || numVerts == 4 || numVerts == 6 );
		digest.Add( silhouette, numVerts );
	}

	CHECK_EQ( numHit, 50 );
	CHECK_EQ( digest.Get(), 0x5b61b431 );
}

// the smallest box around points, not exactly the smallest
TEST( bounds, BoxFromPoints ) {
	idRandom random( 3 );

	for ( int i = 0; i < 30; i++ ) {
		const idBox from = RandomBox( random );
		idVec3      points[8];
		idBox       box;

		from.ToPoints( points );
		box.FromPoints( points, 8 );
		for ( const idVec3 &point : points ) {
			CHECK( box.Expand( 0.01f ).ContainsPoint( point ) );
		}
		CHECK( box.GetVolume() < from.GetVolume() * 3.0f );

		idBox       both = from;
		const idBox other = RandomBox( random );
		both.AddBox( other );
		other.ToPoints( points );
		for ( const idVec3 &point : points ) {
			CHECK( both.Expand( 0.01f ).ContainsPoint( point ) );
		}
	}
}

TEST( bounds, BoxMoves ) {
	idRandom random( 5 );

	for ( int i = 0; i < 50; i++ ) {
		const idBox  from = RandomBox( random );
		const idVec3 move = RandomVec3( random, 50.0f );
		idVec3       vec = RandomVec3( random, 1.0f );
		vec.Normalize();
		const idRotation rotation(
			RandomVec3( random, 30.0f ), vec, random.CRandomFloat() * 400.0f );
		const float angle =
			idMath::ClampFloat( -360.0f, 360.0f, rotation.GetAngle() );
		idBox  moved, turned, line, arc;
		idVec3 points[8];

		from.ToPoints( points );
		moved.FromBoxTranslation( from, move );
		turned.FromBoxRotation( from, rotation );
		line.FromPointTranslation( points[0], move );
		arc.FromPointRotation( points[0], rotation );

		for ( float part = 0.0f; part <= 1.0f; part += 0.0625f ) {
			const idRotation turn(
				rotation.GetOrigin(), rotation.GetVec(), angle * part );

			for ( const idVec3 &point : points ) {
				CHECK( moved.Expand( 0.01f ).ContainsPoint(
					point + move * part ) );
				CHECK( turned.Expand( 0.01f ).ContainsPoint( turn * point ) );
			}
			CHECK(
				line.Expand( 0.01f ).ContainsPoint( points[0] + move * part ) );
			CHECK( arc.Expand( 0.01f ).ContainsPoint( turn * points[0] ) );
		}

		// and not larger than that
		CHECK_NEAR( line.GetExtents().Length(), move.Length() * 0.5f, 1e-2f );
		CHECK_NEAR( arc.GetExtents().z, 0.0f, 1e-2f );
	}

	// a quarter of a circle
	idBox arc;
	arc.FromPointRotation( idVec3( 10.0f, 0.0f, 0.0f ),
		idRotation( vec3_origin, idVec3( 0.0f, 0.0f, 1.0f ), 90.0f ) );
	CHECK( arc.GetExtents().Compare(
		idVec3( 1.464466f, 7.071068f, 0.0f ), 1e-3f ) );
}

/*
==============================================================================

    Frustums: what the renderer culls with

==============================================================================
*/

TEST( bounds, Frustum ) {
	idFrustum frustum;

	CHECK( !frustum.IsValid() );
	frustum.SetOrigin( vec3_origin );
	frustum.SetAxis( mat3_identity );
	frustum.SetSize( 1.0f, 10.0f, 10.0f, 5.0f );
	CHECK( frustum.IsValid() );

	// near is on x. The size is at the far end
	CHECK( frustum.ContainsPoint( idVec3( 10.0f, 9.9f, 4.9f ) ) );
	CHECK( frustum.ContainsPoint( idVec3( 5.0f, 4.9f, 0.0f ) ) );
	CHECK( !frustum.ContainsPoint( idVec3( 5.0f, 5.1f, 0.0f ) ) );
	CHECK( !frustum.ContainsPoint( idVec3( 0.9f, 0.0f, 0.0f ) ) );

	// its planes look outwards, wherever it is
	const idMat3 turn( 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f );
	frustum.SetOrigin( idVec3( 100.0f, 0.0f, 0.0f ) );
	frustum.SetAxis( turn );
	CHECK( frustum.GetCenter() == idVec3( 100.0f, 5.5f, 0.0f ) );

	idRandom random( 6 );
	idPlane  planes[6];
	frustum.ToPlanes( planes );
	for ( int i = 0; i < 500; i++ ) {
		const idVec3 point = frustum.GetCenter() + RandomVec3( random, 12.0f );
		bool         inside = true;

		for ( const idPlane &plane : planes ) {
			inside &= plane.Distance( point ) <= 0.0f;
		}
		CHECK_EQ( inside, frustum.ContainsPoint( point ) );
	}

	// the angle stays
	frustum.MoveFarDistance( 20.0f );
	CHECK_EQ( frustum.GetLeft(), 20.0f );
}

/*
================
CheckVolume

Culled means that no point of a volume is in the frustum. Not culled means
nothing. The intersection is exact
================
*/
template<typename volume>
static void CheckVolume( const idFrustum &frustum, const idVec3 points[8],
	const volume &body, bool culled, bool intersects, int &numCulled,
	idTestDigest &digest ) {
	CHECK( !( culled && intersects ) );
	ForPointsInside( points, [&]( const idVec3 &point ) {
		if ( frustum.ContainsPoint( point ) ) {
			CHECK( !culled );
			CHECK( intersects );
		}
	} );
	digest.Add( culled ).Add( intersects );
	numCulled += culled;

	// where it is on the screen
	idBounds   projection;
	const bool visible = frustum.ProjectionBounds( body, projection );
	digest.Add( visible );
	if ( visible ) {
		digest.Add( projection );
	}
}

TEST( bounds, FrustumCull ) {
	idRandom     random( 4 );
	idTestDigest digest;
	int          numCulled[4] = {};

	for ( int i = 0; i < 300; i++ ) {
		const idFrustum frustum = RandomFrustum( random );
		const idBounds  bounds = RandomBounds( random );
		const idBox     box = RandomBox( random );
		const idFrustum other = RandomFrustum( random );
		idVec3          points[8];

		bounds.ToPoints( points );
		CheckVolume( frustum, points, bounds, frustum.CullBounds( bounds ),
			frustum.IntersectsBounds( bounds ), numCulled[0], digest );

		box.ToPoints( points );
		CheckVolume( frustum, points, box, frustum.CullBox( box ),
			frustum.IntersectsBox( box ), numCulled[1], digest );

		other.ToPoints( points );
		CheckVolume( frustum, points, other, frustum.CullFrustum( other ),
			frustum.IntersectsFrustum( other ), numCulled[2], digest );

		const idWinding winding( points, 4 );
		const idVec3    flat[8] = {
            points[0],
            points[1],
            points[2],
            points[3],
            points[0],
            points[1],
            points[2],
            points[3],
		};
		CheckVolume( frustum, flat, winding, frustum.CullWinding( winding ),
			frustum.IntersectsWinding( winding ), numCulled[3], digest );

		const idSphere sphere( box.GetCenter(), box.GetExtents().x );
		const bool     culled = frustum.CullSphere( sphere );
		if ( frustum.ContainsPoint( sphere.GetOrigin() ) ) {
			CHECK( !culled );
			CHECK( frustum.IntersectsSphere( sphere ) );
		}
		digest.Add( culled ).Add( frustum.IntersectsSphere( sphere ) );

		const idVec3 end = other.GetOrigin();
		float        scale1 = 0.0f, scale2 = 0.0f;
		CHECK( frustum.LineIntersection( frustum.GetOrigin()
				+ frustum.GetAxis()[0] * frustum.GetFarDistance() * 0.9f,
			end ) );
		digest.Add( frustum.LineIntersection( box.GetCenter(), end ) );
		digest.Add( frustum.RayIntersection(
			box.GetCenter(), end - box.GetCenter(), scale1, scale2 ) );
		digest.Add( scale1 ).Add( scale2 );
	}

	for ( const int num : numCulled ) {
		CHECK( num > 200 && num < 300 );
	}
	CHECK_EQ( digest.Get(), 0xf1146b82 );
}

// a light seen from a point: how the shadow frustums are made
TEST( bounds, FrustumFromProjection ) {
	idRandom     random( 5 );
	idTestDigest digest;
	int          numMade = 0;

	for ( int i = 0; i < 100; i++ ) {
		const idBox  box = RandomBox( random );
		const idVec3 origin = RandomVec3( random, 40.0f );
		idFrustum    frustum;

		if ( !frustum.FromProjection( box, origin, 100.0f ) ) {
			continue;
		}
		numMade++;

		idVec3 points[8];
		frustum.ToPoints( points );
		digest.Add( points, 8 );
		CHECK( frustum.IntersectsBox( box ) );

		idFrustum closer = frustum;
		if ( closer.ConstrainToBox( box ) ) {
			CHECK( closer.GetFarDistance() <= frustum.GetFarDistance() );
			digest.Add( closer.GetNearDistance() );
			digest.Add( closer.GetFarDistance() );
		}

		// box of the light against what the view sees
		const idFrustum view = RandomFrustum( random );
		idBounds        projection;
		if ( view.ClippedProjectionBounds( frustum, box, projection ) ) {
			digest.Add( projection );
		}
	}
	CHECK_EQ( numMade, 99 );
	CHECK_EQ( digest.Get(), 0x2ac83aa9 );
}
