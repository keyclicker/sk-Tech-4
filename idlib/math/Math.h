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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#pragma once

/*
==============================================================================

  Math

==============================================================================
*/

#ifdef INFINITY
#undef INFINITY
#endif

#ifdef FLT_EPSILON
#undef FLT_EPSILON
#endif

#define DEG2RAD( a ) ( ( a ) * idMath::M_DEG2RAD )
#define RAD2DEG( a ) ( ( a ) * idMath::M_RAD2DEG )

#define SEC2MS( t ) ( idMath::FtoiFast( ( t ) * idMath::M_SEC2MS ) )
#define MS2SEC( t ) ( ( t ) * idMath::M_MS2SEC )

#define ANGLE2SHORT( x ) \
	( idMath::FtoiFast( ( x ) * 65536.0f / 360.0f ) & 65535 )
#define SHORT2ANGLE( x ) ( ( x ) * ( 360.0f / 65536.0f ) )

#define ANGLE2BYTE( x ) ( idMath::FtoiFast( ( x ) * 256.0f / 360.0f ) & 255 )
#define BYTE2ANGLE( x ) ( ( x ) * ( 360.0f / 256.0f ) )

// the bits of a float. Of anything that is not 32 bits wide this won't compile
#define FLOAT_BITS( f ) ( std::bit_cast<unsigned int>( f ) )

#define FLOATSIGNBITSET( f )    ( FLOAT_BITS( f ) >> 31 )
#define FLOATSIGNBITNOTSET( f ) ( ~FLOAT_BITS( f ) >> 31 )
#define FLOATNOTZERO( f )       ( FLOAT_BITS( f ) & 0x7fffffffu )
#define INTSIGNBITSET( i )      ( (unsigned int)( i ) >> 31 )
#define INTSIGNBITNOTSET( i )   ( ~(unsigned int)( i ) >> 31 )

// also true for infinity
#define FLOAT_IS_NAN( x ) ( ( FLOAT_BITS( x ) & 0x7f800000 ) == 0x7f800000 )
#define FLOAT_IS_INF( x ) ( ( FLOAT_BITS( x ) & 0x7fffffff ) == 0x7f800000 )
#define FLOAT_IS_IND( x ) ( FLOAT_BITS( x ) == 0xffc00000 )
#define FLOAT_IS_DENORMAL( x )              \
	( ( FLOAT_BITS( x ) & 0x7f800000 ) == 0 \
		&& ( FLOAT_BITS( x ) & 0x007fffff ) != 0 )

#define IEEE_FLT_MANTISSA_BITS 23
#define IEEE_FLT_EXPONENT_BITS 8
#define IEEE_FLT_EXPONENT_BIAS 127
#define IEEE_FLT_SIGN_BIT      31

#define IEEE_DBL_MANTISSA_BITS 52
#define IEEE_DBL_EXPONENT_BITS 11
#define IEEE_DBL_EXPONENT_BIAS 1023
#define IEEE_DBL_SIGN_BIT      63

#define IEEE_DBLE_MANTISSA_BITS 63
#define IEEE_DBLE_EXPONENT_BITS 15
#define IEEE_DBLE_EXPONENT_BIAS 0
#define IEEE_DBLE_SIGN_BIT      79

template<class T>
ID_INLINE int MaxIndex( T x, T y ) {
	return ( x > y ) ? 0 : 1;
}
template<class T>
ID_INLINE int MinIndex( T x, T y ) {
	return ( x < y ) ? 0 : 1;
}

template<class T>
ID_INLINE T Max3( T x, T y, T z ) {
	return ( x > y ) ? ( ( x > z ) ? x : z ) : ( ( y > z ) ? y : z );
}
template<class T>
ID_INLINE T Min3( T x, T y, T z ) {
	return ( x < y ) ? ( ( x < z ) ? x : z ) : ( ( y < z ) ? y : z );
}
template<class T>
ID_INLINE int Max3Index( T x, T y, T z ) {
	return ( x > y ) ? ( ( x > z ) ? 0 : 2 ) : ( ( y > z ) ? 1 : 2 );
}
template<class T>
ID_INLINE int Min3Index( T x, T y, T z ) {
	return ( x < y ) ? ( ( x < z ) ? 0 : 2 ) : ( ( y < z ) ? 1 : 2 );
}

template<class T>
ID_INLINE T Sign( T f ) {
	return ( f > 0 ) ? 1 : ( ( f < 0 ) ? -1 : 0 );
}
template<class T>
ID_INLINE T Square( T x ) {
	return x * x;
}
template<class T>
ID_INLINE T Cube( T x ) {
	return x * x * x;
}

class idMath {
public:
	static void Init();

	// reciprocal square root, returns huge number when x == 0.0
	static float RSqrt( float x );

	// inverse square root with 32 bits precision, returns huge number when x ==
	// 0.0
	static float InvSqrt( float x );

	// inverse square root with 16 bits precision, returns huge number when x ==
	// 0.0
	static float InvSqrt16( float x );

	// inverse square root with 64 bits precision, returns huge number when x ==
	// 0.0
	static double InvSqrt64( float x );

	static float Sqrt( float x );    // square root with 32 bits precision
	static float Sqrt16( float x );  // square root with 16 bits precision
	static double Sqrt64( float x ); // square root with 64 bits precision

	static float Sin( float a ); // sine with 32 bits precision

	// sine with 16 bits precision, maximum absolute error is 2.3082e-09
	static float Sin16( float a );
	static double Sin64( float a ); // sine with 64 bits precision

	static float Cos( float a ); // cosine with 32 bits precision

	// cosine with 16 bits precision, maximum absolute error is 2.3082e-09
	static float Cos16( float a );
	static double Cos64( float a ); // cosine with 64 bits precision

	// sine and cosine with 32 bits precision
	static void SinCos( float a, float &s, float &c );

	// sine and cosine with 16 bits precision
	static void SinCos16( float a, float &s, float &c );

	// sine and cosine with 64 bits precision
	static void SinCos64( float a, double &s, double &c );

	static float Tan( float a ); // tangent with 32 bits precision

	// tangent with 16 bits precision, maximum absolute error is 1.8897e-08
	static float Tan16( float a );
	static double Tan64( float a ); // tangent with 64 bits precision

	// arc sine with 32 bits precision, input is clamped to [-1, 1] to avoid a
	// silent NaN
	static float ASin( float a );

	// arc sine with 16 bits precision, maximum absolute error is 6.7626e-05
	static float ASin16( float a );
	static double ASin64( float a ); // arc sine with 64 bits precision

	// arc cosine with 32 bits precision, input is clamped to [-1, 1] to avoid a
	// silent NaN
	static float ACos( float a );

	// arc cosine with 16 bits precision, maximum absolute error is 6.7626e-05
	static float ACos16( float a );
	static double ACos64( float a ); // arc cosine with 64 bits precision

	static float ATan( float a ); // arc tangent with 32 bits precision

	// arc tangent with 16 bits precision, maximum absolute error is 1.3593e-08
	static float ATan16( float a );

	// arc tangent with 64 bits precision
	static double ATan64( float a );

	static float ATan( float y, float x ); // arc tangent with 32 bits precision

	// arc tangent with 16 bits precision, maximum absolute error is 1.3593e-08
	static float ATan16( float y, float x );

	// arc tangent with 64 bits precision
	static double ATan64( float y, float x );

	// x raised to the power y with 32 bits precision
	static float Pow( float x, float y );

	// x raised to the power y with 16 bits precision
	static float Pow16( float x, float y );

	// x raised to the power y with 64 bits precision
	static double Pow64( float x, float y );

	// e raised to the power f with 32 bits precision
	static float Exp( float f );

	// e raised to the power f with 16 bits precision
	static float Exp16( float f );

	// e raised to the power f with 64 bits precision
	static double Exp64( float f );

	static float Log( float f );    // natural logarithm with 32 bits precision
	static float Log16( float f );  // natural logarithm with 16 bits precision
	static double Log64( float f ); // natural logarithm with 64 bits precision

	static constexpr int IPow(
		int x, int y ); // integral x raised to the power y

	// integral base-2 logarithm of the floating point value
	static constexpr int ILog2( float f );
	static constexpr int ILog2(
		int i ); // integral base-2 logarithm of the integer value

	// minimum number of bits required to represent ceil( f )
	static constexpr int BitsForFloat( float f );

	// minimum number of bits required to represent i, none for 0
	static constexpr int BitsForInteger( int i );

	// returns 0x00000000 if x >= 0.0f and returns 0xFFFFFFFF if x <= -0.0f
	static constexpr int MaskForFloatSign( float f );

	// returns 0x00000000 if x >= 0 and returns 0xFFFFFFFF if x < 0
	static constexpr int MaskForIntegerSign( int i );

	// round x down to the nearest power of 2
	static constexpr int FloorPowerOfTwo( int x );
	static constexpr int CeilPowerOfTwo(
		int x ); // round x up to the nearest power of 2
	static constexpr bool IsPowerOfTwo(
		int x );                            // returns true if x is a power of 2
	static constexpr int BitCount( int x ); // returns the number of 1 bits in x
	static constexpr int BitReverse( int x ); // returns the bit reverse of x

	// returns the absolute value of the integer value (for reference only)
	static constexpr int Abs( int x );

	// returns the absolute value of the floating point value
	static float Fabs( float f );

	// returns the largest integer that is less than or equal to the given value
	static float Floor( float f );

	// returns the smallest integer that is greater than or equal to the given
	// value
	static float Ceil( float f );
	static float Rint( float f ); // returns the nearest integer
	static int Ftoi( float f );   // float to int conversion

	// fast float to int conversion but uses current FPU round mode (default
	// round nearest)
	static int FtoiFast( float f );
	static unsigned int Ftol( float f ); // float to int conversion

	// fast float to int conversion but uses current FPU round mode (default
	// round nearest)
	static unsigned int FtolFast( float );

	static constexpr signed char ClampChar( int i );
	static constexpr signed short ClampShort( int i );
	static constexpr int ClampInt( int min, int max, int value );
	static constexpr float ClampFloat( float min, float max, float value );

	static float AngleNormalize360( float angle );
	static float AngleNormalize180( float angle );
	static float AngleDelta( float angle1, float angle2 );

	static int FloatToBits( float f, int exponentBits, int mantissaBits );
	static float BitsToFloat( int i, int exponentBits, int mantissaBits );

	static int FloatHash( const float *array, const int numFloats );

	static constexpr float PI = 3.14159265358979323846f;
	static constexpr float TWO_PI = 2.0f * PI;
	static constexpr float HALF_PI = 0.5f * PI;
	static constexpr float ONEFOURTH_PI = 0.25f * PI;
	static constexpr float E = 2.71828182845904523536f;
	static constexpr float SQRT_TWO = 1.41421356237309504880f;
	static constexpr float SQRT_THREE = 1.73205080756887729352f;
	static constexpr float SQRT_1OVER2 = 0.70710678118654752440f;
	static constexpr float SQRT_1OVER3 = 0.57735026918962576450f;

	static constexpr float M_DEG2RAD = PI / 180.0f; // degrees to radians
	static constexpr float M_RAD2DEG = 180.0f / PI; // radians to degrees
	static constexpr float M_SEC2MS = 1000.0f;      // seconds to milliseconds
	static constexpr float M_MS2SEC = 0.001f;       // milliseconds to seconds

	// huge number which should be larger than any valid number used
	static constexpr float INFINITY = 1e30f;

	// smallest positive number such that 1.0+FLT_EPSILON != 1.0
	static constexpr float FLT_EPSILON = 1.192092896e-07f;

private:
	enum {
		LOOKUP_BITS = 8,
		EXP_POS = 23,
		EXP_BIAS = 127,
		LOOKUP_POS = ( EXP_POS - LOOKUP_BITS ),
		SEED_POS = ( EXP_POS - 8 ),
		SQRT_TABLE_SIZE = ( 2 << LOOKUP_BITS ),
		LOOKUP_MASK = ( SQRT_TABLE_SIZE - 1 )
	};

	// first guess of 1 / sqrt( x ), good for 8 bits
	static float InvSqrtSeed( float x );

	static dword iSqrt[SQRT_TABLE_SIZE];
	static bool  initialized;
};

ID_INLINE float idMath::RSqrt( float x ) {
	const float y = x * 0.5f;
	const int   i = 0x5f3759df - ( std::bit_cast<int>( x ) >> 1 );
	const float r = std::bit_cast<float>( i );

	return r * ( 1.5f - r * r * y );
}

ID_INLINE float idMath::InvSqrtSeed( float x ) {
	assert( initialized );

	const dword bits = std::bit_cast<dword>( x );
	const dword exponent = ( bits >> EXP_POS ) & 0xFF;
	const dword halved = ( ( 3 * EXP_BIAS - 1 ) - exponent ) >> 1;

	return std::bit_cast<float>(
		( halved << EXP_POS ) | iSqrt[( bits >> LOOKUP_POS ) & LOOKUP_MASK] );
}

// each step of Newton's doubles the number of correct bits
ID_INLINE float idMath::InvSqrt16( float x ) {
	const double y = x * 0.5f;
	double       r = InvSqrtSeed( x );

	r = r * ( 1.5f - r * r * y );
	return (float)r;
}

ID_INLINE float idMath::InvSqrt( float x ) {
	const double y = x * 0.5f;
	double       r = InvSqrtSeed( x );

	r = r * ( 1.5f - r * r * y );
	r = r * ( 1.5f - r * r * y );
	return (float)r;
}

ID_INLINE double idMath::InvSqrt64( float x ) {
	const double y = x * 0.5f;
	double       r = InvSqrtSeed( x );

	r = r * ( 1.5f - r * r * y );
	r = r * ( 1.5f - r * r * y );
	r = r * ( 1.5f - r * r * y );
	return r;
}

ID_INLINE float idMath::Sqrt16( float x ) {
	return x * InvSqrt16( x );
}

ID_INLINE float idMath::Sqrt( float x ) {
	return x * InvSqrt( x );
}

ID_INLINE double idMath::Sqrt64( float x ) {
	return x * InvSqrt64( x );
}

ID_INLINE float idMath::Sin( float a ) {
	return sinf( a );
}

ID_INLINE float idMath::Sin16( float a ) {
	float s;

	if ( ( a < 0.0f ) || ( a >= TWO_PI ) ) {
		a -= floorf( a / TWO_PI ) * TWO_PI;
	}
	if ( a < PI ) {
		if ( a > HALF_PI ) {
			a = PI - a;
		}
	} else {
		if ( a > PI + HALF_PI ) {
			a = a - TWO_PI;
		} else {
			a = PI - a;
		}
	}
	s = a * a;
	return a
		* ( ( ( ( ( -2.39e-08f * s + 2.7526e-06f ) * s - 1.98409e-04f ) * s
				  + 8.3333315e-03f )
					* s
				- 1.666666664e-01f )
				* s
			+ 1.0f );
}

ID_INLINE double idMath::Sin64( float a ) {
	return sin( a );
}

ID_INLINE float idMath::Cos( float a ) {
	return cosf( a );
}

ID_INLINE float idMath::Cos16( float a ) {
	float s, d;

	if ( ( a < 0.0f ) || ( a >= TWO_PI ) ) {
		a -= floorf( a / TWO_PI ) * TWO_PI;
	}
	if ( a < PI ) {
		if ( a > HALF_PI ) {
			a = PI - a;
			d = -1.0f;
		} else {
			d = 1.0f;
		}
	} else {
		if ( a > PI + HALF_PI ) {
			a = a - TWO_PI;
			d = 1.0f;
		} else {
			a = PI - a;
			d = -1.0f;
		}
	}
	s = a * a;
	return d
		* ( ( ( ( ( -2.605e-07f * s + 2.47609e-05f ) * s - 1.3888397e-03f ) * s
				  + 4.16666418e-02f )
					* s
				- 4.999999963e-01f )
				* s
			+ 1.0f );
}

ID_INLINE double idMath::Cos64( float a ) {
	return cos( a );
}

ID_INLINE void idMath::SinCos( float a, float &s, float &c ) {
	s = sinf( a );
	c = cosf( a );
}

ID_INLINE void idMath::SinCos16( float a, float &s, float &c ) {
	float t, d;

	if ( ( a < 0.0f ) || ( a >= idMath::TWO_PI ) ) {
		a -= floorf( a / idMath::TWO_PI ) * idMath::TWO_PI;
	}
	if ( a < PI ) {
		if ( a > HALF_PI ) {
			a = PI - a;
			d = -1.0f;
		} else {
			d = 1.0f;
		}
	} else {
		if ( a > PI + HALF_PI ) {
			a = a - TWO_PI;
			d = 1.0f;
		} else {
			a = PI - a;
			d = -1.0f;
		}
	}
	t = a * a;
	s = a
		* ( ( ( ( ( -2.39e-08f * t + 2.7526e-06f ) * t - 1.98409e-04f ) * t
				  + 8.3333315e-03f )
					* t
				- 1.666666664e-01f )
				* t
			+ 1.0f );
	c = d
		* ( ( ( ( ( -2.605e-07f * t + 2.47609e-05f ) * t - 1.3888397e-03f ) * t
				  + 4.16666418e-02f )
					* t
				- 4.999999963e-01f )
				* t
			+ 1.0f );
}

ID_INLINE void idMath::SinCos64( float a, double &s, double &c ) {
	s = sin( a );
	c = cos( a );
}

ID_INLINE float idMath::Tan( float a ) {
	return tanf( a );
}

ID_INLINE float idMath::Tan16( float a ) {
	float s;
	bool  reciprocal;

	if ( ( a < 0.0f ) || ( a >= PI ) ) {
		a -= floorf( a / PI ) * PI;
	}
	if ( a < HALF_PI ) {
		if ( a > ONEFOURTH_PI ) {
			a = HALF_PI - a;
			reciprocal = true;
		} else {
			reciprocal = false;
		}
	} else {
		if ( a > HALF_PI + ONEFOURTH_PI ) {
			a = a - PI;
			reciprocal = false;
		} else {
			a = HALF_PI - a;
			reciprocal = true;
		}
	}
	s = a * a;
	s = a
		* ( ( ( ( ( ( 9.5168091e-03f * s + 2.900525e-03f ) * s
					  + 2.45650893e-02f )
						* s
					+ 5.33740603e-02f )
					  * s
				  + 1.333923995e-01f )
					* s
				+ 3.333314036e-01f )
				* s
			+ 1.0f );
	if ( reciprocal ) {
		return 1.0f / s;
	} else {
		return s;
	}
}

ID_INLINE double idMath::Tan64( float a ) {
	return tan( a );
}

ID_INLINE float idMath::ASin( float a ) {
	if ( a <= -1.0f ) {
		return -HALF_PI;
	}
	if ( a >= 1.0f ) {
		return HALF_PI;
	}
	return asinf( a );
}

ID_INLINE float idMath::ASin16( float a ) {
	if ( FLOATSIGNBITSET( a ) ) {
		if ( a <= -1.0f ) {
			return -HALF_PI;
		}
		a = fabs( a );
		return ( ( ( -0.0187293f * a + 0.0742610f ) * a - 0.2121144f ) * a
				   + 1.5707288f )
			* sqrt( 1.0f - a )
			- HALF_PI;
	} else {
		if ( a >= 1.0f ) {
			return HALF_PI;
		}
		return HALF_PI
			- ( ( ( -0.0187293f * a + 0.0742610f ) * a - 0.2121144f ) * a
				  + 1.5707288f )
			* sqrt( 1.0f - a );
	}
}

ID_INLINE double idMath::ASin64( float a ) {
	if ( a <= -1.0f ) {
		return -HALF_PI;
	}
	if ( a >= 1.0f ) {
		return HALF_PI;
	}
	return asin( a );
}

ID_INLINE float idMath::ACos( float a ) {
	if ( a <= -1.0f ) {
		return PI;
	}
	if ( a >= 1.0f ) {
		return 0.0f;
	}
	return acosf( a );
}

ID_INLINE float idMath::ACos16( float a ) {
	if ( FLOATSIGNBITSET( a ) ) {
		if ( a <= -1.0f ) {
			return PI;
		}
		a = fabs( a );
		return PI
			- ( ( ( -0.0187293f * a + 0.0742610f ) * a - 0.2121144f ) * a
				  + 1.5707288f )
			* sqrt( 1.0f - a );
	} else {
		if ( a >= 1.0f ) {
			return 0.0f;
		}
		return ( ( ( -0.0187293f * a + 0.0742610f ) * a - 0.2121144f ) * a
				   + 1.5707288f )
			* sqrt( 1.0f - a );
	}
}

ID_INLINE double idMath::ACos64( float a ) {
	if ( a <= -1.0f ) {
		return PI;
	}
	if ( a >= 1.0f ) {
		return 0.0f;
	}
	return acos( a );
}

ID_INLINE float idMath::ATan( float a ) {
	return atanf( a );
}

ID_INLINE float idMath::ATan16( float a ) {
	float s;

	if ( fabs( a ) > 1.0f ) {
		a = 1.0f / a;
		s = a * a;
		s = -( ( ( ( ( ( ( ( ( 0.0028662257f * s - 0.0161657367f ) * s
							   + 0.0429096138f )
								 * s
							 - 0.0752896400f )
							   * s
						   + 0.1065626393f )
							 * s
						 - 0.1420889944f )
						   * s
					   + 0.1999355085f )
						 * s
					 - 0.3333314528f )
				   * s )
				+ 1.0f )
			* a;
		if ( FLOATSIGNBITSET( a ) ) {
			return s - HALF_PI;
		} else {
			return s + HALF_PI;
		}
	} else {
		s = a * a;
		return ( ( ( ( ( ( ( ( ( 0.0028662257f * s - 0.0161657367f ) * s
								 + 0.0429096138f )
								   * s
							   - 0.0752896400f )
								 * s
							 + 0.1065626393f )
							   * s
						   - 0.1420889944f )
							 * s
						 + 0.1999355085f )
						   * s
					   - 0.3333314528f )
					 * s )
				   + 1.0f )
			* a;
	}
}

ID_INLINE double idMath::ATan64( float a ) {
	return atan( a );
}

ID_INLINE float idMath::ATan( float y, float x ) {
	return atan2f( y, x );
}

ID_INLINE float idMath::ATan16( float y, float x ) {
	float a, s;

	if ( fabs( y ) > fabs( x ) ) {
		a = x / y;
		s = a * a;
		s = -( ( ( ( ( ( ( ( ( 0.0028662257f * s - 0.0161657367f ) * s
							   + 0.0429096138f )
								 * s
							 - 0.0752896400f )
							   * s
						   + 0.1065626393f )
							 * s
						 - 0.1420889944f )
						   * s
					   + 0.1999355085f )
						 * s
					 - 0.3333314528f )
				   * s )
				+ 1.0f )
			* a;
		if ( FLOATSIGNBITSET( a ) ) {
			return s - HALF_PI;
		} else {
			return s + HALF_PI;
		}
	} else {
		a = y / x;
		s = a * a;
		return ( ( ( ( ( ( ( ( ( 0.0028662257f * s - 0.0161657367f ) * s
								 + 0.0429096138f )
								   * s
							   - 0.0752896400f )
								 * s
							 + 0.1065626393f )
							   * s
						   - 0.1420889944f )
							 * s
						 + 0.1999355085f )
						   * s
					   - 0.3333314528f )
					 * s )
				   + 1.0f )
			* a;
	}
}

ID_INLINE double idMath::ATan64( float y, float x ) {
	return atan2( y, x );
}

ID_INLINE float idMath::Pow( float x, float y ) {
	return powf( x, y );
}

ID_INLINE float idMath::Pow16( float x, float y ) {
	return Exp16( y * Log16( x ) );
}

ID_INLINE double idMath::Pow64( float x, float y ) {
	return pow( x, y );
}

ID_INLINE float idMath::Exp( float f ) {
	return expf( f );
}

ID_INLINE float idMath::Exp16( float f ) {
	float x = f * 1.44269504088896340f; // multiply with ( 1 / log( 2 ) )

	// round x down
	const int bits = std::bit_cast<int>( x );
	const int sign = bits >> IEEE_FLT_SIGN_BIT;
	const int exponent = ILog2( x );
	const int mantissa = ( bits & ( ( 1 << IEEE_FLT_MANTISSA_BITS ) - 1 ) )
		| ( 1 << IEEE_FLT_MANTISSA_BITS );
	const int i = sign
		^ ( exponent < 0 ? 0
						 : mantissa >> ( IEEE_FLT_MANTISSA_BITS - exponent ) );

	// 2 to the power of that
	float y = std::bit_cast<float>(
		( i + IEEE_FLT_EXPONENT_BIAS ) << IEEE_FLT_MANTISSA_BITS );

	x -= (float)i;
	if ( x >= 0.5f ) {
		x -= 0.5f;
		y *= 1.4142135623730950488f; // multiply with sqrt( 2 )
	}
	const float x2 = x * x;
	const float p = x * ( 7.2152891511493f + x2 * 0.0576900723731f );
	const float q = 20.8189237930062f + x2;
	return y * ( q + p ) / ( q - p );
}

ID_INLINE double idMath::Exp64( float f ) {
	return exp( f );
}

ID_INLINE float idMath::Log( float f ) {
	return logf( f );
}

ID_INLINE float idMath::Log16( float f ) {
	const int exponent = ILog2( f );

	// get value in the range [.5, 1>
	float y = std::bit_cast<float>( std::bit_cast<int>( f )
		- ( exponent + 1 ) * ( 1 << IEEE_FLT_MANTISSA_BITS ) );
	y *= 1.4142135623730950488f; // multiply with sqrt( 2 )
	y = ( y - 1.0f ) / ( y + 1.0f );

	const float y2 = y * y;
	y = y
		* ( 2.000000000046727f
			+ y2
				* ( 0.666666635059382f
					+ y2
						* ( 0.4000059794795f
							+ y2
								* ( 0.28525381498f + y2 * 0.2376245609f ) ) ) );
	y += 0.693147180559945f * ( (float)exponent + 0.5f );
	return y;
}

ID_INLINE double idMath::Log64( float f ) {
	return log( f );
}

constexpr int idMath::IPow( int x, int y ) {
	int r = 1;
	for ( ; y > 0; y-- ) {
		r *= x;
	}
	return r;
}

constexpr int idMath::ILog2( float f ) {
	return ( ( std::bit_cast<int>( f ) >> IEEE_FLT_MANTISSA_BITS )
			   & ( ( 1 << IEEE_FLT_EXPONENT_BITS ) - 1 ) )
		- IEEE_FLT_EXPONENT_BIAS;
}

constexpr int idMath::ILog2( int i ) {
	return BitsForInteger( i ) - 1;
}

constexpr int idMath::BitsForFloat( float f ) {
	return ILog2( f ) + 1;
}

constexpr int idMath::BitsForInteger( int i ) {
	return std::bit_width( (unsigned int)i );
}

constexpr int idMath::MaskForFloatSign( float f ) {
	return std::bit_cast<int>( f ) >> 31;
}

constexpr int idMath::MaskForIntegerSign( int i ) {
	return ( i >> 31 );
}

constexpr int idMath::FloorPowerOfTwo( int x ) {
	return CeilPowerOfTwo( x ) >> 1;
}

constexpr int idMath::CeilPowerOfTwo( int x ) {
	x--;
	x |= x >> 1;
	x |= x >> 2;
	x |= x >> 4;
	x |= x >> 8;
	x |= x >> 16;
	x++;
	return x;
}

constexpr bool idMath::IsPowerOfTwo( int x ) {
	return ( x & ( x - 1 ) ) == 0 && x > 0;
}

constexpr int idMath::BitCount( int x ) {
	return std::popcount( (unsigned int)x );
}

constexpr int idMath::BitReverse( int x ) {
	x = ( ( ( x >> 1 ) & 0x55555555 ) | ( ( x & 0x55555555 ) << 1 ) );
	x = ( ( ( x >> 2 ) & 0x33333333 ) | ( ( x & 0x33333333 ) << 2 ) );
	x = ( ( ( x >> 4 ) & 0x0f0f0f0f ) | ( ( x & 0x0f0f0f0f ) << 4 ) );
	x = ( ( ( x >> 8 ) & 0x00ff00ff ) | ( ( x & 0x00ff00ff ) << 8 ) );
	return ( ( x >> 16 ) | ( x << 16 ) );
}

constexpr int idMath::Abs( int x ) {
	return x < 0 ? -x : x;
}

ID_INLINE float idMath::Fabs( float f ) {
	return fabsf( f );
}

ID_INLINE float idMath::Floor( float f ) {
	return floorf( f );
}

ID_INLINE float idMath::Ceil( float f ) {
	return ceilf( f );
}

ID_INLINE float idMath::Rint( float f ) {
	return floorf( f + 0.5f );
}

ID_INLINE int idMath::Ftoi( float f ) {
	return (int)f;
}

ID_INLINE int idMath::FtoiFast( float f ) {
	return (int)f;
}

ID_INLINE unsigned int idMath::Ftol( float f ) {
	return (unsigned int)f;
}

ID_INLINE unsigned int idMath::FtolFast( float f ) {
	return (unsigned int)f;
}

constexpr signed char idMath::ClampChar( int i ) {
	if ( i < -128 ) {
		return -128;
	}
	if ( i > 127 ) {
		return 127;
	}
	return i;
}

constexpr signed short idMath::ClampShort( int i ) {
	if ( i < -32768 ) {
		return -32768;
	}
	if ( i > 32767 ) {
		return 32767;
	}
	return i;
}

constexpr int idMath::ClampInt( int min, int max, int value ) {
	if ( value < min ) {
		return min;
	}
	if ( value > max ) {
		return max;
	}
	return value;
}

constexpr float idMath::ClampFloat( float min, float max, float value ) {
	if ( value < min ) {
		return min;
	}
	if ( value > max ) {
		return max;
	}
	return value;
}

ID_INLINE float idMath::AngleNormalize360( float angle ) {
	if ( ( angle >= 360.0f ) || ( angle < 0.0f ) ) {
		angle -= floor( angle / 360.0f ) * 360.0f;
	}
	return angle;
}

ID_INLINE float idMath::AngleNormalize180( float angle ) {
	angle = AngleNormalize360( angle );
	if ( angle > 180.0f ) {
		angle -= 360.0f;
	}
	return angle;
}

ID_INLINE float idMath::AngleDelta( float angle1, float angle2 ) {
	return AngleNormalize180( angle1 - angle2 );
}

ID_INLINE int idMath::FloatHash( const float *array, const int numFloats ) {
	int hash = 0;

	for ( int i = 0; i < numFloats; i++ ) {
		hash ^= std::bit_cast<int>( array[i] );
	}
	return hash;
}
