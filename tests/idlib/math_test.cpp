#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <climits>
#include <cmath>

/*
==============================================================================

    Scalars, vectors and rotations

    The C library's sin and friends are not the same to the last bit
    everywhere, not even on two CPUs with one glibc: whatever goes through
    them is compared with a tolerance. The rest is IEEE arithmetic, without
    fused multiply-adds, and is pinned exactly: the simulation and the
    network prediction are made of it.

==============================================================================
*/

// monsters, particles and sounds play the same in a demo because of this
// a struct of math types is cleared by T(), without a memset
TEST( math, ValueInitialized ) {
	struct state_t {
		idVec3   origin;
		idMat3   axis;
		idBounds bounds;
		idPlane  plane;
	};
	static const byte zeros[sizeof( state_t )] = {};

	alignas( state_t ) byte memory[sizeof( state_t )];
	memset( memory, 0xff, sizeof( memory ) );
	new ( memory ) state_t();
	CHECK( memcmp( memory, zeros, sizeof( memory ) ) == 0 );
}

TEST( math, RandomSequence ) {
	idRandom         random( 0 );
	static const int first[] = { 1, 3534, 1015, 14284 };
	for ( const int expected : first ) {
		CHECK_EQ( random.RandomInt(), expected );
	}

	random.SetSeed( -12345 );
	idTestDigest digest;
	for ( int i = 0; i < 1000; i++ ) {
		digest.Add( random.RandomInt() );
		digest.Add( random.RandomInt( 1 + i ) );
		digest.Add( random.RandomFloat() );
		digest.Add( random.CRandomFloat() );
	}
	CHECK_EQ( digest.Get(), 0x83b73522 );
	CHECK_EQ( random.GetSeed(), 0x46c5a327 );

	// no step for nothing
	CHECK_EQ( random.RandomInt( 0 ), 0 );
	CHECK_EQ( random.GetSeed(), 0x46c5a327 );
}

TEST( math, Random2Sequence ) {
	idRandom2        random( 0 );
	static const int first[] = { 29535, 10546, 30441, 21300 };
	for ( const int expected : first ) {
		CHECK_EQ( random.RandomInt(), expected );
	}

	idTestDigest digest;
	for ( int i = 0; i < 1000; i++ ) {
		digest.Add( random.RandomInt() );
		digest.Add( random.RandomInt( 1 + i ) );
		digest.Add( random.RandomFloat() );
		digest.Add( random.CRandomFloat() );
	}
	CHECK_EQ( digest.Get(), 0x3635df4b );

	// more than there is
	CHECK( random.RandomInt( 65536 ) <= idRandom2::MAX_RAND );
	CHECK( random.RandomInt( INT_MAX ) <= idRandom2::MAX_RAND );
}

TEST( math, Integers ) {
	static const struct {
		int x;
		int floor, ceil;
		int log2;
		int bits;
		int reversed;
	} table[] = {
		{ 1, 1, 1, 0, 1, INT_MIN },
		{ 2, 2, 2, 1, 1, 0x40000000 },
		{ 3, 2, 4, 1, 2, static_cast<int>( 0xc0000000 ) },
		{ 100, 64, 128, 6, 3, 0x26000000 },
		{ 1024, 1024, 1024, 10, 1, 0x00200000 },
	};
	for ( const auto &row : table ) {
		CHECK_EQ( idMath::CeilPowerOfTwo( row.x ), row.ceil );
		CHECK_EQ( idMath::IsPowerOfTwo( row.x ), row.floor == row.x );
		CHECK_EQ( idMath::ILog2( row.x ), row.log2 );
		CHECK_EQ( idMath::BitsForInteger( row.x ), row.log2 + 1 );
		CHECK_EQ( idMath::BitCount( row.x ), row.bits );
		CHECK_EQ( idMath::BitReverse( row.x ), row.reversed );
	}

	// half of what it says, for a power of two
	CHECK_EQ( idMath::FloorPowerOfTwo( 100 ), 64 );
	CHECK_EQ( idMath::FloorPowerOfTwo( 64 ), 32 );

	CHECK_EQ( idMath::IPow( 3, 5 ), 243 );
	CHECK_EQ( idMath::IPow( 3, 0 ), 1 );
	CHECK_EQ( idMath::BitsForInteger( 0 ), 0 );
	CHECK_EQ( idMath::BitsForInteger( 0x01ffffff ), 25 );
	CHECK_EQ( idMath::ILog2( 0.3f ), -2 );
	CHECK_EQ( idMath::ClampChar( 200 ), 127 );
	CHECK_EQ( idMath::ClampShort( -40000 ), -32768 );
	CHECK_EQ( idMath::ClampInt( 1, 5, 9 ), 5 );
	CHECK_EQ( idMath::MaskForFloatSign( -0.0f ), -1 );
	CHECK_EQ( idMath::MaskForIntegerSign( 5 ), 0 );
}

// all of them cut the fraction, the comments say FtoiFast rounds
TEST( math, FloatToInt ) {
	static const float values[] = { 0.5f, 1.5f, 2.5f, -0.5f, -1.7f, 1e9f };
	static const int   cut[] = { 0, 1, 2, 0, -1, 1000000000 };

	for ( int i = 0; i < 6; i++ ) {
		CHECK_EQ( idMath::Ftoi( values[i] ), cut[i] );
		CHECK_EQ( idMath::FtoiFast( values[i] ), cut[i] );
	}
	CHECK_EQ( idMath::Ftol( 2.9f ), 2u );
	CHECK_EQ( idMath::Rint( 0.5f ), 1.0f );
	CHECK_EQ( idMath::Rint( -0.5f ), 0.0f );
	CHECK_EQ( idMath::Rint( 2.5f ), 3.0f );
	CHECK_EQ( idMath::Floor( -1.5f ), -2.0f );
	CHECK_EQ( idMath::Ceil( -1.5f ), -1.0f );
}

TEST( math, Angles ) {
	CHECK_EQ( idMath::AngleNormalize360( -90.0f ), 270.0f );
	CHECK_EQ( idMath::AngleNormalize360( 360.0f ), 0.0f );
	CHECK_EQ( idMath::AngleNormalize360( 725.5f ), 5.5f );
	CHECK_EQ( idMath::AngleNormalize180( 180.0f ), 180.0f );
	CHECK_EQ( idMath::AngleNormalize180( 181.0f ), -179.0f );
	CHECK_EQ( idMath::AngleDelta( 10.0f, 350.0f ), 20.0f );

	const idAngles angles( -30.0f, 400.0f, 180.0f );
	idAngles       a = angles;
	CHECK_EQ( a.Normalize360().ToString(), "330 40 180" );
	CHECK_EQ( a.Normalize180().ToString(), "-30 40 180" );
	a.Clamp( idAngles( -10.0f, 0.0f, 0.0f ), idAngles( 0.0f, 30.0f, 90.0f ) );
	CHECK_EQ( a.ToString(), "-10 30 90" );

	// a rotation turns the other way, see RotationSigns
	CHECK( idAngles( 0.0f, 90.0f, 0.0f )
			.ToAngularVelocity()
			.Compare( idVec3( 0.0f, 0.0f, -idMath::HALF_PI ), 1e-5f ) );
}

// a table and two steps of Newton. Nearly all lengths come from this
TEST( math, SquareRoots ) {
	idTestDigest digest;

	for ( float x = 1e-6f; x < 1e6f; x *= 1.37f ) {
		digest.Add( idMath::InvSqrt( x ) ).Add( idMath::Sqrt( x ) );
		digest.Add( idMath::InvSqrt16( x ) ).Add( idMath::Sqrt16( x ) );
		digest.Add( idMath::InvSqrt64( x ) ).Add( idMath::RSqrt( x ) );

		const double exact = std::sqrt( static_cast<double>( x ) );
		CHECK_NEAR( idMath::Sqrt( x ) / exact, 1.0, 1e-6 );
		CHECK_NEAR( idMath::Sqrt16( x ) / exact, 1.0, 1e-4 );
		CHECK_NEAR( idMath::Sqrt64( x ) / exact, 1.0, 1e-12 );
		CHECK_NEAR( idMath::RSqrt( x ) * exact, 1.0, 2e-3 );
	}
	CHECK_EQ( digest.Get(), 0xbdc472d5 );
	CHECK_EQ( idMath::Sqrt( 0.0f ), 0.0f );
}

// the versions with 16 bits are polynomials of id's own
TEST( math, Functions16 ) {
	idTestDigest digest;

	for ( float a = -10.0f; a < 10.0f; a += 0.173f ) {
		float s, c;

		idMath::SinCos16( a, s, c );
		CHECK_EQ( s, idMath::Sin16( a ) );
		CHECK_EQ( c, idMath::Cos16( a ) );
		CHECK_NEAR( s, std::sin( a ), 1e-5 );
		CHECK_NEAR( c, std::cos( a ), 1e-5 );
		CHECK_NEAR( idMath::ATan16( a ), std::atan( a ), 1e-5 );
		CHECK_NEAR( idMath::Exp16( a ) / std::exp( a ), 1.0, 1e-4 );
		digest.Add( s ).Add( c ).Add( idMath::Tan16( a ) );
		digest.Add( idMath::ATan16( a ) ).Add( idMath::Exp16( a ) );
	}
	for ( float a = -1.0f; a <= 1.0f; a += 0.0625f ) {
		CHECK_NEAR( idMath::ASin16( a ), std::asin( a ), 1e-4 );
		CHECK_NEAR( idMath::ACos16( a ), std::acos( a ), 1e-4 );
		digest.Add( idMath::ASin16( a ) ).Add( idMath::ACos16( a ) );
	}
	for ( float a = 0.01f; a < 1000.0f; a *= 1.7f ) {
		CHECK_NEAR( idMath::Log16( a ), std::log( a ), 1e-4 );
		CHECK_NEAR( idMath::Pow16( a, 0.5f ) / std::sqrt( a ), 1.0, 1e-3 );
		digest.Add( idMath::Log16( a ) ).Add( idMath::Pow16( a, 1.7f ) );
	}
	CHECK_EQ( digest.Get(), 0xc19469d5 );
}

/*
================
RandomVec3

One call after the other: the order of arguments is up to the compiler
================
*/
static idVec3 RandomVec3( idRandom &random, float scale = 1.0f ) {
	idVec3 v;

	for ( int i = 0; i < 3; i++ ) {
		v[i] = random.CRandomFloat() * scale;
	}
	return v;
}

/*
================
SameTrigEverywhere

The digests are the same for every compiler and C library: a simulation in
a browser must not drift away from the one on a server
================
*/
TEST( math, SameTrigEverywhere ) {
	idTestDigest digest;

	for ( int i = -20000; i <= 20000; i++ ) {
		const float a = i * 0.0007f;
		const float far = i * 97.0f;

		digest.Add( idMath::Sin( a ) ).Add( idMath::Cos( a ) );
		digest.Add( idMath::Sin( far ) ).Add( idMath::Cos( far ) );
		digest.Add( idMath::Tan( a ) ).Add( idMath::ATan( a ) );
		digest.Add( idMath::ATan( a, 0.3f ) ).Add( idMath::ATan( 0.3f, a ) );

		const float unit = i / 20000.0f;
		digest.Add( idMath::ASin( unit ) ).Add( idMath::ACos( unit ) );
	}
	CHECK_EQ( digest.Get(), 0xc479118f );
}

// the C library is right to the last bit or the one before
TEST( math, TrigPrecision ) {
	double worst = 0.0;

	const auto compare = [&worst]( double value, double expected ) {
		worst = Max( worst, fabs( value - expected ) );
	};

	for ( int i = -30000; i <= 30000; i++ ) {
		const double a = i * 0.0011;
		const double unit = i / 30000.0;

		compare( idMath::Sin64( a ), sin( a ) );
		compare( idMath::Cos64( a ), cos( a ) );
		compare( idMath::ATan64( a ), atan( a ) );
		compare( idMath::ATan64( a, 0.7 ), atan2( a, 0.7 ) );
		compare( idMath::ATan64( -0.7, a ), atan2( -0.7, a ) );
		compare( idMath::ASin64( unit ), asin( unit ) );
		compare( idMath::ACos64( unit ), acos( unit ) );

		const double t = tan( a );
		compare( idMath::Tan64( a ) / t, i ? 1.0 : idMath::Tan64( a ) / t );
	}
	CHECK( worst < 1e-15 );
}

TEST( math, TrigCases ) {
	const float inf = idMath::INFINITY;

	// the axes, and zeros with a sign
	CHECK_EQ( idMath::ATan( 0.0f, 1.0f ), 0.0f );
	CHECK_EQ( idMath::ATan( 1.0f, 0.0f ), idMath::HALF_PI );
	CHECK_EQ( idMath::ATan( -1.0f, 0.0f ), -idMath::HALF_PI );
	CHECK_EQ( idMath::ATan( 0.0f, -1.0f ), idMath::PI );
	CHECK_EQ( idMath::ATan( -0.0f, -1.0f ), -idMath::PI );
	CHECK_EQ( idMath::ATan( 0.0f, 0.0f ), 0.0f );
	CHECK_EQ( idMath::ATan( 5.0f, 5.0f ), idMath::ONEFOURTH_PI );
	CHECK_EQ( idMath::ATan( inf, 5.0f ), idMath::HALF_PI );

	// out of range is clamped
	CHECK_EQ( idMath::ASin( 2.0f ), idMath::HALF_PI );
	CHECK_EQ( idMath::ACos( -2.0f ), idMath::PI );

	// no longer precise, but still an angle
	CHECK( idMath::Fabs( idMath::Sin( 1e30f ) ) <= 1.0f );
	CHECK( isnan( idMath::Sin( std::numeric_limits<float>::infinity() ) ) );
	CHECK( isnan( idMath::ATan( NAN, 1.0f ) ) );
}

TEST( math, Vec3 ) {
	idRandom     random( 3 );
	idTestDigest digest;

	for ( int i = 0; i < 200; i++ ) {
		const idVec3 a = RandomVec3( random, 100.0f );
		const idVec3 b = RandomVec3( random );
		idVec3       n = b;

		const float length = n.Normalize();
		CHECK_NEAR( n.Length(), 1.0f, 1e-5f );
		digest.Add( n ).Add( length ).Add( a / length ).Add( a * b );
		digest.Add( a.Cross( b ) ).Add( a.LengthFast() );

		// not a basis for a steep vector. It stays, ragdolls were tuned
		// with it: decision 35
		idVec3 left, up;
		n.OrthogonalBasis( left, up );
		if ( idMath::Fabs( n.z ) <= 0.7f ) {
			CHECK_NEAR( left * n, 0.0f, 1e-5f );
			CHECK_NEAR( left * up, 0.0f, 1e-5f );
		}
		digest.Add( left ).Add( up );

		n.NormalVectors( left, up );
		CHECK_NEAR( left * n, 0.0f, 1e-5f );
		digest.Add( left ).Add( up );

		idVec3 p = a;
		p.ProjectOntoPlane( n, 1.001f );
		CHECK_NEAR( p * n, 0.0f, 0.2f );
		digest.Add( p );
		p.Truncate( 10.0f );
		CHECK( p.Length() <= 10.001f );
		digest.Add( p );
		p.Lerp( a, b, 0.3f );
		digest.Add( p );
	}
	CHECK_EQ( digest.Get(), 0xe706f8ef );
}

TEST( math, Vec3Cases ) {
	idVec3 v( 0.0f, 0.0f, 0.0f );
	CHECK_EQ( v.Normalize(), 0.0f );
	CHECK( v == vec3_origin );

	v.Set( 0.4f, -0.6f, 2.5f );
	v.Snap();
	CHECK( v == idVec3( 0.0f, -1.0f, 3.0f ) );
	v.Set( 1.7f, -1.7f, 2.5f );
	v.SnapInt();
	CHECK( v == idVec3( 1.0f, -1.0f, 2.0f ) );

	v.Set( 1.0f, 1e-7f, 0.0f );
	CHECK( v.FixDegenerateNormal() );
	CHECK( v == idVec3( 1.0f, 0.0f, 0.0f ) );
	v.Set( 0.0f, 0.0f, 0.99f );
	CHECK( v.FixDegenerateNormal() );
	CHECK( v == idVec3( 0.0f, 0.0f, 1.0f ) );
	v.Set( 1e-40f, 1.0f, 0.0f );
	CHECK( v.FixDenormals() );
	CHECK( v == idVec3( 0.0f, 1.0f, 0.0f ) );

	CHECK_EQ( idVec3( 0.0f, 0.0f, 5.0f ).ToYaw(), 0.0f );
	CHECK_NEAR( idVec3( 0.0f, -1.0f, 0.0f ).ToYaw(), 270.0f, 1e-4f );
	CHECK_NEAR( idVec3( 1.0f, 0.0f, 1.0f ).ToPitch(), 45.0f, 1e-3f );

	// down is not 45, and the comparison of two angles has to know it
	CHECK( idVec3( 0.0f, 1.0f, -1.0f )
			.ToAngles()
			.Compare( idAngles( -315.0f, 90.0f, 0.0f ), 1e-3f ) );

	const idVec3 point( -1.0f, 2.0f, 3.0f );
	CHECK( point.ToPolar().ToVec3().Compare( point, 1e-5f ) );

	v.SLerp( idVec3( 1.0f, 0.0f, 0.0f ), idVec3( 0.0f, 1.0f, 0.0f ), 0.5f );
	CHECK( v.Compare( idVec3( 0.70710f, 0.70710f, 0.0f ), 1e-4f ) );
}

TEST( math, OtherVectors ) {
	const idVec2 two( 3.0f, 4.0f );
	CHECK_NEAR( two.Length(), 5.0f, 1e-5f );
	CHECK_EQ( two * two, 25.0f );

	const idVec4 four( 1.0f, 2.0f, 3.0f, 4.0f );
	CHECK_EQ( four.LengthSqr(), 30.0f );
	CHECK( four.ToVec3() == idVec3( 1.0f, 2.0f, 3.0f ) );

	const idVec5 five( idVec3( 1.0f, 2.0f, 3.0f ), idVec2( 4.0f, 5.0f ) );
	CHECK_EQ( five.ToString(), "1 2 3 4 5" );

	idVec6 six( 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f );
	CHECK_EQ( six * six, 91.0f );
	CHECK( six.SubVec3( 1 ) == idVec3( 4.0f, 5.0f, 6.0f ) );
	CHECK_NEAR( six.Normalize(), std::sqrt( 91.0f ), 1e-5f );

	idVecX x( 5 ), y( 5 );
	x.Random( 1, -1.0f, 1.0f );
	y.Random( 2, -1.0f, 1.0f );
	idTestDigest digest;
	digest.Add( x.ToFloatPtr(), 5 );
	digest.Add( ( x + y * 2.0f ).ToFloatPtr(), 5 );
	digest.Add( ( x - y / 3.0f ).ToFloatPtr(), 5 );
	digest.Add( x * y ).Add( x.Length() );
	x.SwapElements( 0, 4 );
	x.ChangeSize( 7, true );
	CHECK_EQ( x[6], 0.0f );
	digest.Add( x.ToFloatPtr(), 7 );
	CHECK_EQ( digest.Get(), 0xecd7a828 );
}

/*
================
WriteThroughView

Optimized with strict aliasing, these return a stale number if a vector may
not look at the memory of another one
================
*/
template<class vector_t, class view_t>
[[gnu::noinline]] static float WriteThroughView(
	vector_t &vector, view_t &view ) {
	vector.x = 1.0f;
	view.x = 2.0f;
	return vector.x;
}

/*
================
CopyThroughView
================
*/
template<class vector_t, class view_t>
[[gnu::noinline]] static float CopyThroughView(
	vector_t &vector, view_t &view ) {
	const view_t before = view;

	vector = vector_t( 5.0f, 5.0f, 5.0f, 5.0f );

	const view_t after = view;
	return before[0] + after[0];
}

/*
================
SumOfSecond

Writes 0, 1, 2 and 3 to the second number, and reads it by an index
================
*/
template<class vector_t>
[[gnu::noinline]] static float SumOfSecond(
	vector_t &vector, float vector_t::*second, int index ) {
	const vector_t &readOnly = vector;
	float           sum = 0.0f;

	for ( int i = 0; i < 4; i++ ) {
		vector.*second = i;
		sum += readOnly[index];
	}
	return sum;
}

TEST( math, IndexedNumbers ) {
	idVec5    five( vec3_origin, vec2_origin );
	idAngles  angles( 0.0f, 0.0f, 0.0f );
	idQuat    quat( 0.0f, 0.0f, 0.0f, 1.0f );
	idCQuat   cquat( 0.0f, 0.0f, 0.0f );
	idComplex complex( 0.0f, 0.0f );
	idPolar3  polar( 1.0f, 0.0f, 0.0f );

	CHECK_EQ( SumOfSecond( five, &idVec5::y, 1 ), 6.0f );
	CHECK_EQ( SumOfSecond( angles, &idAngles::yaw, 1 ), 6.0f );
	CHECK_EQ( SumOfSecond( quat, &idQuat::y, 1 ), 6.0f );
	CHECK_EQ( SumOfSecond( cquat, &idCQuat::y, 1 ), 6.0f );
	CHECK_EQ( SumOfSecond( complex, &idComplex::i, 1 ), 6.0f );
	CHECK_EQ( SumOfSecond( polar, &idPolar3::theta, 1 ), 6.0f );
}

TEST( math, VectorViews ) {
	idVec3  three( 0.0f, 0.0f, 0.0f );
	idVec4  four( 1.0f, 0.0f, 0.0f, 0.0f );
	idVec5  five( vec3_origin, vec2_origin );
	idPlane plane( 1.0f, 0.0f, 0.0f, 0.0f );

	CHECK_EQ( CopyThroughView( four, four.ToVec3() ), 6.0f );
	CHECK_EQ( CopyThroughView( plane, plane.Normal() ), 6.0f );
	CHECK_EQ( CopyThroughView( plane, plane.ToVec4() ), 10.0f );

	CHECK_EQ( WriteThroughView( three, three.ToVec2() ), 2.0f );
	CHECK_EQ( WriteThroughView( four, four.ToVec2() ), 2.0f );
	CHECK_EQ( WriteThroughView( four, four.ToVec3() ), 2.0f );
	CHECK_EQ( WriteThroughView( five, five.ToVec3() ), 2.0f );
}

/*
==============================================================================

    Rotations. All of these go through sin and cos

==============================================================================
*/

TEST( math, RotationsAgree ) {
	idRandom random( 4 );

	for ( int i = 0; i < 100; i++ ) {
		const idVec3   a = RandomVec3( random, 85.0f );
		const idVec3   point = RandomVec3( random, 10.0f );
		const idAngles angles( a.x, a.y * 2.0f, a.z * 2.0f );
		const idMat3   axis = angles.ToMat3();
		const idVec3   rotated = point * axis;

		// one rotation in all of its forms
		CHECK( ( point * angles.ToQuat().ToMat3() ).Compare( rotated, 1e-3f ) );
		CHECK( ( point * axis.ToQuat().ToMat3() ).Compare( rotated, 1e-3f ) );
		CHECK( ( point * axis.ToCQuat().ToMat3() ).Compare( rotated, 1e-2f ) );
		CHECK( ( point * axis.ToAngles().ToMat3() ).Compare( rotated, 1e-2f ) );
		CHECK(
			( point * axis.ToRotation().ToMat3() ).Compare( rotated, 1e-2f ) );
		CHECK( ( axis.ToMat4() * point ).Compare( axis * point, 1e-4f ) );
		CHECK( ( axis.ToQuat() * point ).Compare( rotated, 1e-3f ) );

		idVec3 forward, right, up;
		angles.ToVectors( &forward, &right, &up );
		CHECK( forward.Compare( axis[0], 1e-5f ) );
		CHECK( right.Compare( -axis[1], 1e-5f ) );
		CHECK( up.Compare( axis[2], 1e-5f ) );
	}
}

// the conventions: which way things turn
TEST( math, RotationSigns ) {
	const idVec3 x( 1.0f, 0.0f, 0.0f );
	const idVec3 y( 0.0f, 1.0f, 0.0f );
	const idVec3 z( 0.0f, 0.0f, 1.0f );

	CHECK( ( x * idAngles( 0.0f, 90.0f, 0.0f ).ToMat3() ).Compare( y, 1e-5f ) );
	CHECK(
		( x * idAngles( 90.0f, 0.0f, 0.0f ).ToMat3() ).Compare( -z, 1e-5f ) );
	CHECK( ( y * idAngles( 0.0f, 0.0f, 90.0f ).ToMat3() ).Compare( z, 1e-5f ) );

	// a rotation turns the other way
	const idRotation rotation( vec3_origin, z, 90.0f );
	CHECK( ( rotation * x ).Compare( -y, 1e-5f ) );

	const idRotation around( y, z, 180.0f );
	CHECK( ( around * x ).Compare( idVec3( -1.0f, 2.0f, 0.0f ), 1e-5f ) );

	idRotation wide( vec3_origin, z, 540.0f );
	wide.Normalize180();
	CHECK_EQ( wide.GetAngle(), 180.0f );
	wide.Normalize360();
	CHECK_EQ( ( -wide * 0.5f ).GetAngle(), -90.0f );
}

TEST( math, Quaternions ) {
	const idQuat a( 0.0f, 0.0f, 0.0f, 1.0f );
	const idQuat b( 0.0f, 0.0f, 0.70710678f, 0.70710678f );
	idQuat       q;

	// the ends are exact, the middle is on the arc
	CHECK( q.Slerp( a, b, 0.0f ) == a );
	CHECK( q.Slerp( a, b, 1.0f ) == b );
	q.Slerp( a, b, 0.5f );
	CHECK( q.Compare( idQuat( 0.0f, 0.0f, 0.382683f, 0.923880f ), 1e-4f ) );

	// takes the short way
	q.Slerp( a, -b, 0.5f );
	CHECK( q.Compare( idQuat( 0.0f, 0.0f, -0.382683f, -0.923880f ), 1e-4f )
		|| q.Compare( idQuat( 0.0f, 0.0f, 0.382683f, 0.923880f ), 1e-4f ) );

	CHECK( ( b * b.Inverse() ).Compare( a, 1e-6f ) );
	CHECK_NEAR( idCQuat( 0.6f, 0.0f, 0.0f ).ToQuat().w, 0.8f, 1e-6f );

	idTestDigest digest;
	digest.Add( b * idQuat( 0.1f, 0.2f, 0.3f, 0.4f ) );
	digest.Add( b.ToMat3() ).Add( b * idVec3( 1.0f, 2.0f, 3.0f ) );
	CHECK_EQ( digest.Get(), 0xc7471c95 );
}

/*
==============================================================================

    Planes and lines

==============================================================================
*/

TEST( math, Plane ) {
	idPlane plane;

	CHECK( plane.FromPoints( idVec3( 0.0f, 0.0f, 8.0f ),
		idVec3( 0.0f, 1.0f, 8.0f ), idVec3( 1.0f, 0.0f, 8.0f ) ) );
	CHECK( plane == idPlane( 0.0f, 0.0f, 1.0f, -8.0f ) );
	CHECK( !plane.FromPoints( vec3_origin, vec3_origin, vec3_origin ) );
	plane = idPlane( 0.0f, 0.0f, 1.0f, -8.0f );

	CHECK_EQ( plane.Dist(), 8.0f );
	CHECK_EQ( plane.Distance( idVec3( 5.0f, 5.0f, 10.0f ) ), 2.0f );
	CHECK_EQ( plane.Side( idVec3( 0.0f, 0.0f, 9.0f ), 0.1f ), PLANESIDE_FRONT );
	CHECK_EQ( plane.Side( idVec3( 0.0f, 0.0f, 7.0f ), 0.1f ), PLANESIDE_BACK );
	CHECK_EQ( plane.Side( idVec3( 0.0f, 0.0f, 8.1f ), 0.2f ), PLANESIDE_ON );

	float scale = 0.0f;
	CHECK( plane.RayIntersection(
		vec3_origin, idVec3( 0.0f, 0.0f, 2.0f ), scale ) );
	CHECK_EQ( scale, 4.0f );
	CHECK( !plane.RayIntersection(
		vec3_origin, idVec3( 1.0f, 0.0f, 0.0f ), scale ) );
	CHECK( plane.LineIntersection( vec3_origin, idVec3( 0.0f, 0.0f, 9.0f ) ) );
	CHECK( !plane.LineIntersection( vec3_origin, idVec3( 0.0f, 0.0f, 7.0f ) ) );

	idVec3 start, dir;
	CHECK( plane.PlaneIntersection(
		idPlane( 1.0f, 0.0f, 0.0f, -3.0f ), start, dir ) );
	CHECK( start.Compare( idVec3( 3.0f, 0.0f, 8.0f ), 1e-5f ) );
	CHECK( dir == idVec3( 0.0f, 1.0f, 0.0f ) );

	const idVec3 roof[] = {
		idVec3( 0.0f, 0.0f, 1.0f ),
		idVec3( 4.0f, 0.0f, 3.0f ),
		idVec3( 0.0f, 4.0f, 1.0f ),
		idVec3( 4.0f, 4.0f, 3.0f ),
	};
	CHECK( plane.HeightFit( roof, 4 ) );
	CHECK_NEAR( plane.Distance( roof[1] ), 0.0f, 1e-4f );
}

TEST( math, PlaneTypes ) {
	static const struct {
		idPlane plane;
		int     type;
	} types[] = {
		{ idPlane( 1.0f, 0.0f, 0.0f, 0.0f ), PLANETYPE_X },
		{ idPlane( 0.0f, -1.0f, 0.0f, 0.0f ), PLANETYPE_NEGY },
		{ idPlane( 0.0f, 0.0f, 1.0f, 0.0f ), PLANETYPE_Z },
		{ idPlane( 0.0f, 0.6f, 0.8f, 0.0f ), PLANETYPE_ZEROX },
		{ idPlane( 0.6f, 0.8f, 0.0f, 0.0f ), PLANETYPE_ZEROZ },
		{ idPlane( 0.6f, 0.6f, 0.5f, 0.0f ), PLANETYPE_NONAXIAL },
	};
	for ( const auto &[plane, type] : types ) {
		CHECK_EQ( plane.Type(), type );
	}

	// the collision map compiler snaps its planes with this
	idPlane plane( 0.0f, 0.0f, 0.99999f, -8.001f );
	CHECK( plane.FixDegeneracies( 0.01f ) );
	CHECK_EQ( plane.ToString( 6 ), "0 0 1 -8" );
}

TEST( math, Pluecker ) {
	const idVec3     a( 0.0f, 0.0f, 0.0f ), b( 0.0f, 0.0f, 8.0f );
	const idPluecker line( a, b );
	const idPluecker left(
		idVec3( -1.0f, -4.0f, 4.0f ), idVec3( -1.0f, 4.0f, 4.0f ) );
	const idPluecker right(
		idVec3( 1.0f, -4.0f, 4.0f ), idVec3( 1.0f, 4.0f, 4.0f ) );

	// the sign tells on which side a line passes an edge
	CHECK_EQ( line.PermutedInnerProduct( left ), 64.0f );
	CHECK_EQ( line.PermutedInnerProduct( right ), -64.0f );

	idVec3 start = vec3_origin, dir = vec3_origin;
	CHECK( right.ToRay( start, dir ) );
	CHECK( start.Compare( idVec3( 1.0f, 0.0f, 4.0f ), 1e-4f ) );

	idPluecker cross;
	CHECK( cross.FromPlanes( idPlane( 1.0f, 0.0f, 0.0f, -1.0f ),
		idPlane( 0.0f, 0.0f, 1.0f, -4.0f ) ) );
	CHECK( cross.ToRay( start, dir ) );
	CHECK( start.Compare( idVec3( 1.0f, 0.0f, 4.0f ), 1e-4f ) );
	CHECK_NEAR( line.Distance3DSqr( right ), 1.0f, 1e-4f );
}

/*
==============================================================================

    Polynomials and complex numbers

==============================================================================
*/

TEST( math, Complex ) {
	const idComplex a( 3.0f, 4.0f ), b( 1.0f, -2.0f );

	CHECK( a * b == idComplex( 11.0f, -2.0f ) );
	CHECK( ( a / b ).Compare( idComplex( -1.0f, 2.0f ), 1e-6f ) );
	CHECK_NEAR( a.Abs(), 5.0f, 1e-5f );
	CHECK( a.Sqrt().Compare( idComplex( 2.0f, 1.0f ), 1e-4f ) );
	CHECK( a.Reciprocal().Compare( idComplex( 0.12f, -0.16f ), 1e-6f ) );
}

TEST( math, Polynomial ) {
	// ( x - 1 )( x + 2 )( x - 3 )
	const idPolynomial p( 1.0f, -2.0f, -5.0f, 6.0f );
	float              roots[4];

	CHECK_EQ( p.GetDegree(), 3 );
	CHECK_EQ( p.GetValue( 0.0f ), 6.0f );
	CHECK_EQ( p.GetValue( 2.0f ), -4.0f );
	CHECK_EQ( p.GetDerivative().GetValue( 2.0f ), -1.0f );
	CHECK( p.GetAntiDerivative().GetDerivative().Compare( p, 1e-5f ) );
	CHECK_EQ( ( p + p * 2.0f ).GetValue( 2.0f ), -12.0f );

	CHECK_EQ( p.GetRoots( roots ), 3 );
	for ( int i = 0; i < 3; i++ ) {
		CHECK_NEAR( p.GetValue( roots[i] ), 0.0f, 1e-3f );
	}

	CHECK_EQ( idPolynomial::GetRoots1( 2.0f, -4.0f, roots ), 1 );
	CHECK_EQ( roots[0], 2.0f );
	CHECK_EQ( idPolynomial::GetRoots2( 1.0f, -3.0f, 2.0f, roots ), 2 );
	CHECK_NEAR( roots[0], 1.0f, 1e-5f );
	CHECK_NEAR( roots[1], 2.0f, 1e-5f );
	CHECK_EQ( idPolynomial::GetRoots2( 1.0f, 0.0f, 1.0f, roots ), 0 );
	CHECK_EQ( idPolynomial::GetRoots3( 1.0f, 0.0f, 0.0f, -8.0f, roots ), 1 );
	CHECK_NEAR( roots[0], 2.0f, 1e-4f );

	const idPolynomial fourth( 1.0f, -10.0f, 35.0f, -50.0f, 24.0f );
	CHECK_EQ( fourth.GetRoots( roots ), 4 );
	for ( int i = 0; i < 4; i++ ) {
		CHECK_NEAR( fourth.GetValue( roots[i] ), 0.0f, 1e-2f );
	}

	idComplex complexRoots[4];
	CHECK_EQ( fourth.GetRoots( complexRoots ), 4 );
	for ( int i = 0; i < 4; i++ ) {
		CHECK_NEAR( complexRoots[i].r, i + 1.0f, 1e-2f );
		CHECK_NEAR( complexRoots[i].i, 0.0f, 1e-3f );
	}
}
