#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <algorithm>
#include <array>
#include <vector>

/*
==============================================================================

    SIMDProcessor against plain loops

    A replacement has to give the same bits where one element does not depend
    on another. A sum depends on the order: physics gets it from here, so the
    order of today is pinned with a digest too.

==============================================================================
*/

static const int NUM = 67; // not a multiple of any unrolling

/*
================
RandomFloats
================
*/
static std::vector<float> RandomFloats(
	int count, int seed, float scale = 10.0f ) {
	idRandom           random( seed );
	std::vector<float> floats( count );

	for ( float &f : floats ) {
		f = random.CRandomFloat() * scale;
	}
	return floats;
}

/*
================
RandomArray

For anything that is made of floats
================
*/
template<typename type>
static std::vector<type> RandomArray( int count, int seed ) {
	const std::vector<float> floats =
		RandomFloats( count * sizeof( type ) / sizeof( float ), seed );
	std::vector<type> array( count );

	memcpy( static_cast<void *>( array.data() ), floats.data(),
		count * sizeof( type ) );
	return array;
}

/*
================
RandomVerts
================
*/
static std::vector<idDrawVert> RandomVerts( int count, int seed ) {
	std::vector<idDrawVert> verts = RandomArray<idDrawVert>( count, seed );

	for ( idDrawVert &vert : verts ) {
		vert.SetColor( 0xff8040ff );
	}
	return verts;
}

/*
================
CheckEach

dst[i] is what the function of i gives, bit for bit, for every count
================
*/
template<typename call, typename reference>
static void CheckEach( call Call, reference Reference ) {
	for ( const int count : { 0, 1, 3, 4, 8, 15, NUM } ) {
		std::vector<float> dst( NUM + 1, 77.0f );

		Call( dst.data(), count );
		for ( int i = 0; i < count; i++ ) {
			CHECK_EQ( dst[i], Reference( i ) );
		}
		CHECK_EQ( dst[count], 77.0f );
	}
}

TEST( simd, Arithmetic ) {
	const std::vector<float> a = RandomFloats( NUM, 1 );
	const std::vector<float> b = RandomFloats( NUM, 2 );
	const float              c = 1.7f;
	idSIMDProcessor         &simd = *SIMDProcessor;

	CheckEach( [&]( float *dst, int n ) { simd.Add( dst, c, a.data(), n ); },
		[&]( int i ) { return c + a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Add( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return a[i] + b[i]; } );
	CheckEach( [&]( float *dst, int n ) { simd.Sub( dst, c, a.data(), n ); },
		[&]( int i ) { return c - a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Sub( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return a[i] - b[i]; } );
	CheckEach( [&]( float *dst, int n ) { simd.Mul( dst, c, a.data(), n ); },
		[&]( int i ) { return c * a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Mul( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return a[i] * b[i]; } );
	CheckEach( [&]( float *dst, int n ) { simd.Div( dst, c, a.data(), n ); },
		[&]( int i ) { return c / a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Div( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return a[i] / b[i]; } );

	CheckEach( [&]( float *dst,
				   int     n ) { simd.Clamp( dst, a.data(), -2.0f, 3.0f, n ); },
		[&]( int i ) { return std::clamp( a[i], -2.0f, 3.0f ); } );
	CheckEach(
		[&]( float *dst, int n ) { simd.ClampMin( dst, a.data(), -2.0f, n ); },
		[&]( int i ) { return std::max( a[i], -2.0f ); } );
	CheckEach(
		[&]( float *dst, int n ) { simd.ClampMax( dst, a.data(), 3.0f, n ); },
		[&]( int i ) { return std::min( a[i], 3.0f ); } );
}

TEST( simd, Accumulate ) {
	const std::vector<float> a = RandomFloats( NUM, 1 );
	const std::vector<float> b = RandomFloats( NUM, 2 );
	const float              c = 1.7f;
	idSIMDProcessor         &simd = *SIMDProcessor;

	// dst starts with 77
	CheckEach( [&]( float *dst, int n ) { simd.MulAdd( dst, c, a.data(), n ); },
		[&]( int i ) { return 77.0f + c * a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.MulAdd( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return 77.0f + a[i] * b[i]; } );
	CheckEach( [&]( float *dst, int n ) { simd.MulSub( dst, c, a.data(), n ); },
		[&]( int i ) { return 77.0f - c * a[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.MulSub( dst, a.data(), b.data(), n ); },
		[&]( int i ) { return 77.0f - a[i] * b[i]; } );
}

// these may write up to the next multiple of 4
TEST( simd, Aligned ) {
	const int           count = NUM, padded = NUM + 1;
	idSIMDProcessor    &simd = *SIMDProcessor;
	alignas( 16 ) float a[padded], b[padded], dst[padded];

	std::ranges::copy( RandomFloats( padded, 1 ), a );
	std::ranges::copy( RandomFloats( padded, 2 ), b );

	const auto check = [&]( auto Reference ) {
		for ( int i = 0; i < count; i++ ) {
			CHECK_EQ( dst[i], Reference( i ) );
		}
	};

	simd.Copy16( dst, a, count );
	check( [&]( int i ) { return a[i]; } );
	simd.Negate16( dst, count );
	check( [&]( int i ) { return -a[i]; } );
	simd.Zero16( dst, count );
	check( [&]( int ) { return 0.0f; } );
	simd.Add16( dst, a, b, count );
	check( [&]( int i ) { return a[i] + b[i]; } );
	simd.Sub16( dst, a, b, count );
	check( [&]( int i ) { return a[i] - b[i]; } );
	simd.AddAssign16( dst, b, count );
	check( [&]( int i ) { return a[i] - b[i] + b[i]; } );
	simd.Mul16( dst, a, 1.7f, count );
	check( [&]( int i ) { return a[i] * 1.7f; } );
	simd.SubAssign16( dst, b, count );
	check( [&]( int i ) { return a[i] * 1.7f - b[i]; } );
	simd.Copy16( dst, a, count );
	simd.MulAssign16( dst, 0.3f, count );
	check( [&]( int i ) { return a[i] * 0.3f; } );

	simd.Memset( dst, 0x55, sizeof( dst ) );
	CHECK_EQ( reinterpret_cast<const byte *>( dst )[sizeof( dst ) - 1], 0x55 );
	simd.Memcpy( dst, a, sizeof( dst ) );
	CHECK( memcmp( dst, a, sizeof( dst ) ) == 0 );
}

/*
==============================================================================

    Dot products, comparisons, limits

==============================================================================
*/

TEST( simd, Dot ) {
	const std::vector<idVec3>     v = RandomArray<idVec3>( NUM, 1 );
	const std::vector<idVec3>     w = RandomArray<idVec3>( NUM, 2 );
	const std::vector<idPlane>    planes = RandomArray<idPlane>( NUM, 3 );
	const std::vector<idDrawVert> verts = RandomVerts( NUM, 4 );
	const idVec3                  c( 1.5f, -2.5f, 0.3f );
	const idPlane                 plane( 0.3f, 0.6f, -0.7f, 12.0f );
	idSIMDProcessor              &simd = *SIMDProcessor;

	CheckEach( [&]( float *dst, int n ) { simd.Dot( dst, c, v.data(), n ); },
		[&]( int i ) { return c * v[i]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, c, planes.data(), n ); },
		[&]( int i ) { return c * planes[i].Normal() + planes[i][3]; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, c, verts.data(), n ); },
		[&]( int i ) { return c * verts[i].xyz; } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, plane, v.data(), n ); },
		[&]( int i ) { return plane.Distance( v[i] ); } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, plane, planes.data(), n ); },
		[&]( int i ) {
			return plane.Normal() * planes[i].Normal()
				+ plane[3] * planes[i][3];
		} );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, plane, verts.data(), n ); },
		[&]( int i ) { return plane.Distance( verts[i].xyz ); } );
	CheckEach(
		[&]( float *dst, int n ) { simd.Dot( dst, v.data(), w.data(), n ); },
		[&]( int i ) { return v[i] * w[i]; } );
}

TEST( simd, DotSum ) {
	const std::vector<float> a = RandomFloats( NUM, 1 );
	const std::vector<float> b = RandomFloats( NUM, 2 );
	idTestDigest             digest;

	for ( int count = 0; count <= NUM; count++ ) {
		float  dot;
		double exact = 0.0;

		SIMDProcessor->Dot( dot, a.data(), b.data(), count );
		for ( int i = 0; i < count; i++ ) {
			exact += static_cast<double>( a[i] ) * b[i];
		}
		CHECK_NEAR( dot, exact, 1e-3 );
		digest.Add( dot );
	}
	CHECK_EQ( digest.Get(), 0xed4e4469 );
}

TEST( simd, Compare ) {
	std::vector<float> a = RandomFloats( NUM, 1 );
	idSIMDProcessor   &simd = *SIMDProcessor;
	const float        c = a[5];

	// 1 or 0, or one bit of what is there
	const auto check = [&]( auto Call, auto CallBit, auto Reference ) {
		byte dst[NUM], bits[NUM];

		Call( dst );
		memset( bits, 0x10, sizeof( bits ) );
		CallBit( bits );
		for ( int i = 0; i < NUM; i++ ) {
			CHECK_EQ( dst[i], Reference( a[i] ) ? 1 : 0 );
			CHECK_EQ( bits[i], Reference( a[i] ) ? 0x14 : 0x10 );
		}
	};

	check( [&]( byte *dst ) { simd.CmpGT( dst, a.data(), c, NUM ); },
		[&]( byte *dst ) { simd.CmpGT( dst, 2, a.data(), c, NUM ); },
		[&]( float f ) { return f > c; } );
	check( [&]( byte *dst ) { simd.CmpGE( dst, a.data(), c, NUM ); },
		[&]( byte *dst ) { simd.CmpGE( dst, 2, a.data(), c, NUM ); },
		[&]( float f ) { return f >= c; } );
	check( [&]( byte *dst ) { simd.CmpLT( dst, a.data(), c, NUM ); },
		[&]( byte *dst ) { simd.CmpLT( dst, 2, a.data(), c, NUM ); },
		[&]( float f ) { return f < c; } );
	check( [&]( byte *dst ) { simd.CmpLE( dst, a.data(), c, NUM ); },
		[&]( byte *dst ) { simd.CmpLE( dst, 2, a.data(), c, NUM ); },
		[&]( float f ) { return f <= c; } );
}

TEST( simd, MinMax ) {
	const std::vector<float>      floats = RandomFloats( NUM, 1 );
	const std::vector<idVec2>     v2 = RandomArray<idVec2>( NUM, 2 );
	const std::vector<idVec3>     v3 = RandomArray<idVec3>( NUM, 3 );
	const std::vector<idDrawVert> verts = RandomVerts( NUM, 4 );
	const int                     indexes[] = { 3, 7, 66, 3, 20 };
	idSIMDProcessor              &simd = *SIMDProcessor;

	float min, max;
	simd.MinMax( min, max, floats.data(), NUM );
	CHECK_EQ( min, *std::ranges::min_element( floats ) );
	CHECK_EQ( max, *std::ranges::max_element( floats ) );

	idVec2 min2, max2;
	simd.MinMax( min2, max2, v2.data(), NUM );
	CHECK_EQ( min2.y, std::ranges::min( v2, {}, &idVec2::y ).y );
	CHECK_EQ( max2.x, std::ranges::max( v2, {}, &idVec2::x ).x );

	idBounds bounds, expected;
	simd.MinMax( bounds[0], bounds[1], v3.data(), NUM );
	expected.Clear();
	for ( const idVec3 &v : v3 ) {
		expected.AddPoint( v );
	}
	CHECK( bounds == expected );

	simd.MinMax( bounds[0], bounds[1], verts.data(), NUM );
	expected.Clear();
	for ( const idDrawVert &vert : verts ) {
		expected.AddPoint( vert.xyz );
	}
	CHECK( bounds == expected );

	simd.MinMax( bounds[0], bounds[1], verts.data(), indexes, 5 );
	expected.Clear();
	for ( const int index : indexes ) {
		expected.AddPoint( verts[index].xyz );
	}
	CHECK( bounds == expected );

	// nothing at all is the wrong way around
	simd.MinMax( min, max, floats.data(), 0 );
	CHECK_EQ( min, idMath::INFINITY );
	CHECK_EQ( max, -idMath::INFINITY );
}

/*
==============================================================================

    Matrices: unrolled by hand for each small size

==============================================================================
*/

/*
================
CheckVector
================
*/
static void CheckVector( const idVecX &actual, const std::vector<double> &sums,
	idTestDigest &digest ) {
	for ( int i = 0; i < actual.GetSize(); i++ ) {
		CHECK_NEAR( actual[i], sums[i], 1e-4 );
	}
	digest.Add( actual.ToFloatPtr(), actual.GetSize() );
}

TEST( simd, MatrixTimesVector ) {
	idSIMDProcessor &simd = *SIMDProcessor;
	idTestDigest     digest;

	for ( int rows = 1; rows <= 9; rows++ ) {
		for ( int columns = 1; columns <= 9; columns++ ) {
			idMatX m;
			idVecX x, y, dst;

			m.Random( rows, columns, rows * columns, -1.0f, 1.0f );
			x.Random( columns, 1, -1.0f, 1.0f );
			y.Random( rows, 2, -1.0f, 1.0f );

			std::vector<double> mx( rows ), my( columns );
			for ( int i = 0; i < rows; i++ ) {
				for ( int j = 0; j < columns; j++ ) {
					mx[i] += static_cast<double>( m[i][j] ) * x[j];
					my[j] += static_cast<double>( m[i][j] ) * y[i];
				}
			}

			dst.SetSize( rows );
			simd.MatX_MultiplyVecX( dst, m, x );
			CheckVector( dst, mx, digest );
			simd.MatX_MultiplySubVecX( dst, m, x );
			CheckVector( dst, std::vector<double>( rows ), digest );
			simd.MatX_MultiplyAddVecX( dst, m, x );
			CheckVector( dst, mx, digest );

			dst.SetSize( columns );
			simd.MatX_TransposeMultiplyVecX( dst, m, y );
			CheckVector( dst, my, digest );
			simd.MatX_TransposeMultiplySubVecX( dst, m, y );
			CheckVector( dst, std::vector<double>( columns ), digest );
			simd.MatX_TransposeMultiplyAddVecX( dst, m, y );
			CheckVector( dst, my, digest );
		}
	}
	CHECK_EQ( digest.Get(), 0x5ecb9dbc );
}

TEST( simd, MatrixTimesMatrix ) {
	idTestDigest digest;

	for ( int inner = 1; inner <= 8; inner++ ) {
		for ( int size = 1; size <= 8; size++ ) {
			idMatX a, b, dst( size, size );

			// N x inner times inner x N
			a.Random( size, inner, 1, -1.0f, 1.0f );
			b.Random( inner, size, 2, -1.0f, 1.0f );

			const auto check = [&]() {
				for ( int i = 0; i < size; i++ ) {
					for ( int j = 0; j < size; j++ ) {
						double sum = 0.0;
						for ( int k = 0; k < inner; k++ ) {
							sum += static_cast<double>( a[i][k] ) * b[k][j];
						}
						CHECK_NEAR( dst[i][j], sum, 1e-5 );
					}
				}
				digest.Add( dst.ToFloatPtr(), size * size );
			};

			SIMDProcessor->MatX_MultiplyMatX( dst, a, b );
			check();

			idMatX transposed;
			transposed = a.Transpose();
			SIMDProcessor->MatX_TransposeMultiplyMatX( dst, transposed, b );
			check();
		}
	}
	CHECK_EQ( digest.Get(), 0x32f20335 );
}

// L * x = b, and L' * x = b, with ones on the diagonal
TEST( simd, TriangularSolve ) {
	idTestDigest digest;

	for ( int n = 1; n <= 20; n++ ) {
		idMatX lower;
		idVecX b, x( n );

		lower.Random( n, n, n, -0.5f, 0.5f );
		b.Random( n, 1, -1.0f, 1.0f );

		SIMDProcessor->MatX_LowerTriangularSolve(
			lower, x.ToFloatPtr(), b.ToFloatPtr(), n );
		digest.Add( x.ToFloatPtr(), n );
		for ( int i = 0; i < n; i++ ) {
			double sum = x[i];
			for ( int j = 0; j < i; j++ ) {
				sum += lower[i][j] * x[j];
			}
			CHECK_NEAR( sum, b[i], 1e-5 );
		}

		// what is before skip is solved already
		idVecX rest;
		rest = x;
		for ( int skip = 1; skip < n; skip++ ) {
			for ( int i = skip; i < n; i++ ) {
				rest[i] = 0.0f;
			}
			SIMDProcessor->MatX_LowerTriangularSolve(
				lower, rest.ToFloatPtr(), b.ToFloatPtr(), n, skip );
			CHECK( rest.Compare( x, 1e-5f ) );
		}

		SIMDProcessor->MatX_LowerTriangularSolveTranspose(
			lower, x.ToFloatPtr(), b.ToFloatPtr(), n );
		digest.Add( x.ToFloatPtr(), n );
		for ( int i = 0; i < n; i++ ) {
			double sum = x[i];
			for ( int j = i + 1; j < n; j++ ) {
				sum += lower[j][i] * x[j];
			}
			CHECK_NEAR( sum, b[i], 1e-5 );
		}
	}
	CHECK_EQ( digest.Get(), 0x1ebc8d4b );
}

TEST( simd, LDLTFactor ) {
	idTestDigest digest;

	for ( int n = 1; n <= 20; n++ ) {
		idMatX m, factors, product( n, n );
		idVecX inverse( n );

		m.Random( n, n, n, -1.0f, 1.0f );
		m = m * m.Transpose();
		for ( int i = 0; i < n; i++ ) {
			m[i][i] += 1.0f;
		}

		factors = m;
		CHECK( SIMDProcessor->MatX_LDLTFactor( factors, inverse, n ) );
		for ( int i = 0; i < n; i++ ) {
			CHECK_NEAR( inverse[i] * factors[i][i], 1.0f, 1e-6f );
		}
		factors.LDLT_MultiplyFactors( product );
		CHECK( product.Compare( m, 1e-4f ) );

		factors.ClearUpperTriangle();
		digest.Add( factors.ToFloatPtr(), n * n );
		digest.Add( inverse.ToFloatPtr(), n );
	}
	CHECK_EQ( digest.Get(), 0x917490fc );
}

/*
==============================================================================

    Meshes

==============================================================================
*/

/*
================
RandomJoints
================
*/
static std::vector<idJointQuat> RandomJoints( int count, int seed ) {
	std::vector<idJointQuat> joints = RandomArray<idJointQuat>( count, seed );

	for ( idJointQuat &joint : joints ) {
		joint.q.Normalize();
	}
	return joints;
}

TEST( simd, Joints ) {
	const int                      numJoints = 11;
	const std::vector<idJointQuat> quats = RandomJoints( numJoints, 1 );
	const int parents[numJoints] = { -1, 0, 1, 1, 2, 4, 0, 6, 7, 7, 3 };
	std::vector<idJointMat> mats( numJoints ), local;
	idSIMDProcessor        &simd = *SIMDProcessor;

	simd.ConvertJointQuatsToJointMats( mats.data(), quats.data(), numJoints );
	for ( int i = 0; i < numJoints; i++ ) {
		CHECK( mats[i].ToMat3().Compare( quats[i].q.ToMat3(), 0.0f ) );
		CHECK( mats[i].ToVec3() == quats[i].t );
	}

	// joints of a child are in the space of the parent
	local = mats;
	simd.TransformJoints( mats.data(), parents, 1, numJoints - 1 );
	for ( int i = 1; i < numJoints; i++ ) {
		const idVec3 &t = local[i].ToVec3();
		const idVec3  moved = mats[parents[i]] * idVec4( t.x, t.y, t.z, 1.0f );
		CHECK( mats[i].ToVec3().Compare( moved, 1e-4f ) );
	}
	idTestDigest digest;
	digest.Add( mats[0].ToFloatPtr(), numJoints * 12 );
	CHECK_EQ( digest.Get(), 0x740a886b );

	simd.UntransformJoints( mats.data(), parents, 1, numJoints - 1 );
	for ( int i = 0; i < numJoints; i++ ) {
		CHECK( mats[i].Compare( local[i], 1e-3f ) );
	}

	std::vector<idJointQuat> back( numJoints );
	simd.ConvertJointMatsToJointQuats( back.data(), local.data(), numJoints );
	for ( int i = 0; i < numJoints; i++ ) {
		CHECK( back[i].q.ToMat3().Compare( quats[i].q.ToMat3(), 1e-4f ) );
	}

	// only the joints that are asked for. The blend goes through sin
	std::vector<idJointQuat>       blended = quats;
	const std::vector<idJointQuat> other = RandomJoints( numJoints, 2 );
	const int                      index[] = { 2, 5, 9 };
	simd.BlendJoints( blended.data(), other.data(), 0.25f, index, 3 );
	for ( int i = 0; i < numJoints; i++ ) {
		idJointQuat expected = quats[i];
		if ( i == 2 || i == 5 || i == 9 ) {
			expected.q.Slerp( quats[i].q, other[i].q, 0.25f );
			expected.t.Lerp( quats[i].t, other[i].t, 0.25f );
		}
		CHECK( blended[i].q.Compare( expected.q, 1e-5f ) );
		CHECK( blended[i].t.Compare( expected.t, 1e-5f ) );
	}
}

TEST( simd, TransformVerts ) {
	const std::vector<idJointQuat> quats = RandomJoints( 4, 1 );
	std::vector<idJointMat>        mats( 4 );
	std::vector<idDrawVert>        verts = RandomVerts( 3, 1 );

	SIMDProcessor->ConvertJointQuatsToJointMats( mats.data(), quats.data(), 4 );

	// one weight, two, and three. An index is in bytes, 1 ends a vertex
	const std::vector<idVec4> weights = RandomArray<idVec4>( 6, 3 );
	const int                 size = sizeof( idJointMat );
	const int                 index[] = {
        1 * size,
        1,
        0 * size,
        0,
        2 * size,
        1,
        3 * size,
        0,
        1 * size,
        0,
        0 * size,
        1,
	};
	SIMDProcessor->TransformVerts(
		verts.data(), 3, mats.data(), weights.data(), index, 6 );

	CHECK( verts[0].xyz.Compare( mats[1] * weights[0], 1e-4f ) );
	CHECK( verts[1].xyz.Compare(
		mats[0] * weights[1] + mats[2] * weights[2], 1e-4f ) );
	CHECK( verts[2].xyz.Compare(
		mats[3] * weights[3] + mats[1] * weights[4] + mats[0] * weights[5],
		1e-4f ) );
}

TEST( simd, PointCull ) {
	const std::vector<idDrawVert> verts = RandomVerts( NUM, 1 );
	const std::vector<idPlane>    planes = RandomArray<idPlane>( 6, 2 );
	byte                          bits[NUM], total, expectedTotal = 0;
	idVec2                        texCoords[NUM];
	idSIMDProcessor              &simd = *SIMDProcessor;

	simd.TracePointCull( bits, total, 3.0f, planes.data(), verts.data(), NUM );
	for ( int i = 0; i < NUM; i++ ) {
		int expected = 0;
		for ( int j = 0; j < 4; j++ ) {
			const float d = planes[j].Distance( verts[i].xyz );
			expected |= ( d + 3.0f >= 0.0f ) << j;
			expected |= ( d - 3.0f < 0.0f ) << ( j + 4 );
		}
		CHECK_EQ( bits[i], expected );
		expectedTotal |= expected;
	}
	CHECK_EQ( total, expectedTotal );

	simd.DecalPointCull( bits, planes.data(), verts.data(), NUM );
	for ( int i = 0; i < NUM; i++ ) {
		int expected = 0;
		for ( int j = 0; j < 6; j++ ) {
			expected |= ( planes[j].Distance( verts[i].xyz ) >= 0.0f ) << j;
		}
		CHECK_EQ( bits[i], expected );
	}

	simd.OverlayPointCull( bits, texCoords, planes.data(), verts.data(), NUM );
	for ( int i = 0; i < NUM; i++ ) {
		const float s = planes[0].Distance( verts[i].xyz );
		const float t = planes[1].Distance( verts[i].xyz );
		CHECK_EQ( bits[i],
			( s < 0.0f ) | ( t < 0.0f ) << 1 | ( s > 1.0f ) << 2
				| ( t > 1.0f ) << 3 );
		CHECK( texCoords[i] == idVec2( s, t ) );
	}
}

/*
================
AddVerts
================
*/
static void AddVerts(
	idTestDigest &digest, const std::vector<idDrawVert> &verts ) {
	for ( const idDrawVert &vert : verts ) {
		digest.Add( vert.normal );
		digest.Add( vert.tangents[0] ).Add( vert.tangents[1] );
	}
}

TEST( simd, Tangents ) {
	const int               numTris = 20;
	std::vector<idDrawVert> verts = RandomVerts( 12, 1 );
	idSIMDProcessor        &simd = *SIMDProcessor;
	std::vector<idPlane>    planes( numTris ), again( numTris );
	int                     indexes[numTris * 3];

	idRandom random( 1 );
	for ( int i = 0; i < numTris; i++ ) {
		const int first = random.RandomInt( 12 );
		indexes[i * 3 + 0] = first;
		indexes[i * 3 + 1] = ( first + 1 + random.RandomInt( 5 ) ) % 12;
		indexes[i * 3 + 2] = ( first + 6 + random.RandomInt( 5 ) ) % 12;
	}

	simd.DeriveTriPlanes(
		planes.data(), verts.data(), 12, indexes, numTris * 3 );
	for ( int i = 0; i < numTris; i++ ) {
		// clockwise is the front, and a length is right to 12 bits
		idPlane exact( 0.0f, 0.0f, 0.0f, 0.0f );
		CHECK( exact.FromPoints( verts[indexes[i * 3 + 0]].xyz,
			verts[indexes[i * 3 + 1]].xyz, verts[indexes[i * 3 + 2]].xyz ) );
		CHECK( planes[i].Compare( exact, 0.02f ) );
	}

	idTestDigest digest;
	simd.DeriveTangents( again.data(), verts.data(), 12, indexes, numTris * 3 );
	CHECK( memcmp( planes.data(), again.data(), numTris * sizeof( idPlane ) )
		== 0 );
	AddVerts( digest, verts );

	simd.NormalizeTangents( verts.data(), 12 );
	for ( const idDrawVert &vert : verts ) {
		CHECK_NEAR( vert.normal.Length(), 1.0f, 2e-3f );
		CHECK_NEAR( vert.tangents[0].Length(), 1.0f, 2e-3f );
		CHECK_NEAR( vert.tangents[1] * vert.normal, 0.0f, 5e-3f );
	}
	AddVerts( digest, verts );

	std::vector<dominantTri_t> dominant( 12 );
	for ( int i = 0; i < 12; i++ ) {
		dominant[i].v2 = ( i + 1 ) % 12;
		dominant[i].v3 = ( i + 5 ) % 12;
		dominant[i].normalizationScale[0] = 0.1f;
		dominant[i].normalizationScale[1] = 0.2f;
		dominant[i].normalizationScale[2] = 0.3f;
	}
	simd.DeriveUnsmoothedTangents( verts.data(), dominant.data(), 12 );
	const idVec3 a = verts[1].xyz - verts[0].xyz;
	const idVec3 b = verts[5].xyz - verts[0].xyz;
	CHECK( verts[0].normal.Compare( b.Cross( a ) * 0.3f, 1e-3f ) );
	AddVerts( digest, verts );
	CHECK_EQ( digest.Get(), 0xe3012373 );
}

TEST( simd, LightVectors ) {
	const std::vector<idDrawVert> verts = RandomVerts( 8, 1 );
	const int                     indexes[] = { 0, 2, 3, 3, 2, 7 };
	const idVec3        light( 10.0f, 20.0f, 30.0f ), view( -5.0f, 0.0f, 3.0f );
	std::vector<idVec3> vectors( 8, vec3_origin );
	std::vector<idVec4> texCoords( 8, idVec4( 0.0f, 0.0f, 0.0f, 0.0f ) );

	SIMDProcessor->CreateTextureSpaceLightVectors(
		vectors.data(), light, verts.data(), 8, indexes, 6 );
	SIMDProcessor->CreateSpecularTextureCoords(
		texCoords.data(), light, view, verts.data(), 8, indexes, 6 );

	for ( int i = 0; i < 8; i++ ) {
		// vertices that no triangle has are left alone
		if ( std::ranges::find( indexes, i ) == std::end( indexes ) ) {
			CHECK( vectors[i] == vec3_origin );
			CHECK_EQ( texCoords[i].w, 0.0f );
			continue;
		}

		const idDrawVert &vert = verts[i];
		idVec3            toLight = light - vert.xyz, toView = view - vert.xyz;
		CHECK( vectors[i]
			== idVec3( toLight * vert.tangents[0], toLight * vert.tangents[1],
				toLight * vert.normal ) );

		toLight.Normalize();
		toView.Normalize();
		const idVec3 half = toLight + toView;
		CHECK_NEAR( texCoords[i].x, half * vert.tangents[0], 0.05f );
		CHECK_NEAR( texCoords[i].z, half * vert.normal, 0.05f );
		CHECK_EQ( texCoords[i].w, 1.0f );
	}
}

TEST( simd, ShadowCache ) {
	const std::vector<idDrawVert> verts = RandomVerts( 5, 1 );
	const idVec3                  light( 10.0f, 20.0f, 30.0f );
	std::vector<idVec4>           cache( 10 );
	int                           remap[5] = { 0, 1, 0, 0, 1 };

	// a vertex at the place it is, and one at infinity
	CHECK_EQ( SIMDProcessor->CreateShadowCache(
				  cache.data(), remap, light, verts.data(), 5 ),
		6 );
	CHECK_EQ( remap[1], 1 );
	CHECK_EQ( remap[2], 2 );
	CHECK_EQ( remap[3], 4 );
	CHECK( cache[4].ToVec3() == verts[3].xyz );
	CHECK_EQ( cache[4].w, 1.0f );
	CHECK( cache[5].ToVec3() == verts[3].xyz - light );
	CHECK_EQ( cache[5].w, 0.0f );

	CHECK_EQ( SIMDProcessor->CreateVertexProgramShadowCache(
				  cache.data(), verts.data(), 5 ),
		10 );
	CHECK( cache[9].ToVec3() == verts[4].xyz );
	CHECK_EQ( cache[8].w, 1.0f );
	CHECK_EQ( cache[9].w, 0.0f );
}

/*
==============================================================================

    Sound

==============================================================================
*/

TEST( simd, UpSample ) {
	const short  pcm[] = { 100, -200, 300, -32768 };
	const float  left[] = { 0.5f, -1.0f, 0.25f, 0.0f };
	const float  right[] = { 0.125f, 1.0f, -0.25f, 0.0f };
	const float *ogg[] = { left, right };

	// samples are repeated, not interpolated
	for ( const int channels : { 1, 2 } ) {
		for ( const int kHz : { 11025, 22050, 44100 } ) {
			const int repeat = 44100 / kHz;
			float     dest[17];

			dest[4 * repeat] = 77.0f;
			SIMDProcessor->UpSamplePCMTo44kHz( dest, pcm, 4, kHz, channels );
			for ( int i = 0; i < 4 * repeat; i++ ) {
				const int frame = i / channels / repeat;
				CHECK_EQ( dest[i], pcm[frame * channels + i % channels] );
			}

			SIMDProcessor->UpSampleOGGTo44kHz( dest, ogg, 4, kHz, channels );
			for ( int i = 0; i < 4 * repeat; i++ ) {
				const int frame = i / channels / repeat;
				CHECK_EQ( dest[i], ogg[i % channels][frame] * 32768.0f );
			}
			CHECK_EQ( dest[4 * repeat], 77.0f );
		}
	}
}

/*
================
CheckMix

The volume goes from last to current over the buffer. Speakers get the left
or the right channel of a stereo sound
================
*/
template<int numSpeakers, int numChannels>
static void CheckMix( void ( idSIMDProcessor::*Mix )( float *, const float *,
						  int, const float[], const float[] ),
	const std::array<int, numSpeakers> &channels ) {
	const std::vector<float> samples =
		RandomFloats( MIXBUFFER_SAMPLES * numChannels, 1, 1000.0f );
	std::vector<float> mix( MIXBUFFER_SAMPLES * numSpeakers, 5.0f );
	const float        last[6] = { 0.0f, 1.0f, 0.5f, 0.2f, 0.9f, 0.4f };
	const float        current[6] = { 1.0f, 0.0f, 0.5f, 0.3f, 0.1f, 0.6f };

	( SIMDProcessor->*Mix )(
		mix.data(), samples.data(), MIXBUFFER_SAMPLES, last, current );
	for ( int i = 0; i < MIXBUFFER_SAMPLES; i += 97 ) {
		for ( int j = 0; j < numSpeakers; j++ ) {
			const float volume =
				last[j] + ( current[j] - last[j] ) * i / MIXBUFFER_SAMPLES;
			CHECK_NEAR( mix[i * numSpeakers + j],
				5.0f + volume * samples[i * numChannels + channels[j]], 0.1f );
		}
	}
}

TEST( simd, Mix ) {
	CheckMix<2, 1>( &idSIMDProcessor::MixSoundTwoSpeakerMono, { 0, 0 } );
	CheckMix<2, 2>( &idSIMDProcessor::MixSoundTwoSpeakerStereo, { 0, 1 } );
	CheckMix<6, 1>(
		&idSIMDProcessor::MixSoundSixSpeakerMono, { 0, 0, 0, 0, 0, 0 } );
	CheckMix<6, 2>(
		&idSIMDProcessor::MixSoundSixSpeakerStereo, { 0, 1, 0, 0, 0, 1 } );
}

TEST( simd, MixedSoundToSamples ) {
	const float mix[] = { 0.9f, -0.9f, 1000.5f, 40000.0f, -40000.0f };
	const short expected[] = { 0, 0, 1000, 32767, -32768 };
	short       samples[5];

	SIMDProcessor->MixedSoundToSamples( samples, mix, 5 );
	for ( int i = 0; i < 5; i++ ) {
		CHECK_EQ( samples[i], expected[i] );
	}
}
