/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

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

The polynomials and the way angles are reduced are from fdlibm:

Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.

Developed at SunPro, a Sun Microsystems, Inc. business.
Permission to use, copy, modify, and distribute this software is freely
granted, provided that this notice is preserved.
*/

#include "../precompiled.h"

/*
==============================================================================

    Trigonometry that is the same everywhere

    Each C library rounds sin() and its kin in its own way, and a simulation
    that compares one such number ends up somewhere else. These use only
    operations that IEEE 754 defines to the last bit, so a page in a browser
    and a server agree.

    Errors are around 1e-16, rounded to a float the results are the exact
    ones but for a few in a billion.

==============================================================================
*/

static constexpr double HALF_PI_64 = 1.57079632679489661923;
static constexpr double PI_64 = 3.14159265358979323846;

/*
================
ReduceAngle

Leaves -pi/4 to pi/4, returns the number of quarter turns taken off, 0 to 3
================
*/
static int ReduceAngle( double a, double &rest ) {
	// pi/2 in two parts, the first has 33 bits
	static constexpr double HALF_PI_HIGH = 1.57079632673412561417e+00;
	static constexpr double HALF_PI_LOW = 6.07710050650619224932e-11;

	// up to here the product with the first part is exact
	static constexpr double MAX_ANGLE = 1 << 20;

	// a whole number of turns, no longer precise
	if ( !( fabs( a ) < MAX_ANGLE ) ) {
		a = fmod( a, 2.0 * PI_64 );
	}

	// also for a that is not a number
	if ( !( fabs( a ) < MAX_ANGLE ) ) {
		rest = NAN;
		return 0;
	}

	const double turns = floor( a / HALF_PI_64 + 0.5 );
	rest = ( a - turns * HALF_PI_HIGH ) - turns * HALF_PI_LOW;

	return (int)turns & 3;
}

/*
================
Series

c0 + x * c1 + x * x * c2 ...
================
*/
static constexpr double Series( double x, double c0 ) {
	return c0;
}

template<class... rest_t>
static constexpr double Series( double x, double c0, rest_t... rest ) {
	return c0 + x * Series( x, rest... );
}

/*
================
SinSeries

From -pi/4 to pi/4
================
*/
static double SinSeries( double a ) {
	const double s = a * a;

	return a
		+ a * s
		* Series( s, -1.66666666666666324348e-01, 8.33333333332248946124e-03,
			-1.98412698298579493134e-04, 2.75573137070700676789e-06,
			-2.50507602534068634195e-08, 1.58969099521155010221e-10 );
}

/*
================
CosSeries

From -pi/4 to pi/4
================
*/
static double CosSeries( double a ) {
	const double s = a * a;
	const double half = 0.5 * s;
	const double sum = 1.0 - half;

	// what the subtraction rounded away is added back
	return sum
		+ ( ( ( 1.0 - sum ) - half )
			+ s * s
				* Series( s, 4.16666666666666019037e-02,
					-1.38888888888741095749e-03, 2.48015872894767294178e-05,
					-2.75573143513906633035e-07, 2.08757232129817482790e-09,
					-1.13596475577881948265e-11 ) );
}

/*
================
idMath::SinCos64
================
*/
void idMath::SinCos64( double a, double &s, double &c ) {
	double    rest;
	const int quarter = ReduceAngle( a, rest );

	const double restSin = SinSeries( rest );
	const double restCos = CosSeries( rest );

	switch ( quarter ) {
		case 0:
			s = restSin;
			c = restCos;
			break;
		case 1:
			s = restCos;
			c = -restSin;
			break;
		case 2:
			s = -restSin;
			c = -restCos;
			break;
		default:
			s = -restCos;
			c = restSin;
			break;
	}
}

/*
================
idMath::Sin64
================
*/
double idMath::Sin64( double a ) {
	double    rest;
	const int quarter = ReduceAngle( a, rest );

	const double s = ( quarter & 1 ) ? CosSeries( rest ) : SinSeries( rest );
	return ( quarter & 2 ) ? -s : s;
}

/*
================
idMath::Cos64
================
*/
double idMath::Cos64( double a ) {
	double    rest;
	const int quarter = ReduceAngle( a, rest );

	const double c = ( quarter & 1 ) ? SinSeries( rest ) : CosSeries( rest );
	return ( quarter == 1 || quarter == 2 ) ? -c : c;
}

/*
================
idMath::Tan64
================
*/
double idMath::Tan64( double a ) {
	double s, c;

	SinCos64( a, s, c );
	return s / c;
}

/*
================
idMath::ATan64
================
*/
double idMath::ATan64( double a ) {
	// the arc tangents of 0.5, 1 and 1.5, each with what does not fit
	struct table_t {
		double high, low;
	};
	static const table_t table[] = {
		{ 4.63647609000806093515e-01, 2.26987774529616870924e-17 },
		{ 7.85398163397448278999e-01, 3.06161699786838301793e-17 },
		{ 9.82793723247329054082e-01, 1.39033110312309984516e-17 },
		{ 1.57079632679489655800e+00, 6.12323399573676603587e-17 },
	};

	const double x = fabs( a );
	double       rest;
	int          entry;

	// atan( x ) = atan( c ) + atan( ( x - c ) / ( 1 + c * x ) )
	if ( x < 7.0 / 16.0 ) {
		rest = x;
		entry = -1;
	} else if ( x < 11.0 / 16.0 ) {
		rest = ( 2.0 * x - 1.0 ) / ( 2.0 + x );
		entry = 0;
	} else if ( x < 19.0 / 16.0 ) {
		rest = ( x - 1.0 ) / ( x + 1.0 );
		entry = 1;
	} else if ( x < 39.0 / 16.0 ) {
		rest = ( x - 1.5 ) / ( 1.0 + 1.5 * x );
		entry = 2;
	} else {
		rest = -1.0 / x;
		entry = 3;
	}

	const double s = rest * rest;
	const double correction = rest * s
		* Series( s, 3.33333333333329318027e-01, -1.99999999998764832476e-01,
			1.42857142725034663711e-01, -1.11111104054623557880e-01,
			9.09088713343650656196e-02, -7.69187620504482999495e-02,
			6.66107313738753120669e-02, -5.83357013379057348645e-02,
			4.97687799461593236017e-02, -3.65315727442169155270e-02,
			1.62858201153657823623e-02 );

	const double angle = entry < 0
		? rest - correction
		: table[entry].high - ( ( correction - table[entry].low ) - rest );

	return copysign( angle, a );
}

/*
================
idMath::ATan64

The angle of a point, also right for points on the axes, zeros with a sign
and points that are infinitely far away
================
*/
double idMath::ATan64( double y, double x ) {
	const double ax = fabs( x );
	const double ay = fabs( y );
	double       angle;

	if ( ay == 0.0 ) {
		angle = 0.0;
	} else if ( ax == ay ) {
		angle = 0.5 * HALF_PI_64;
	} else if ( ay < ax ) {
		angle = ATan64( ay / ax );
	} else {
		angle = HALF_PI_64 - ATan64( ax / ay );
	}

	// neither smaller nor equal nor larger
	if ( x != x || y != y ) {
		return x + y;
	}

	if ( signbit( x ) ) {
		angle = PI_64 - angle;
	}
	return copysign( angle, y );
}

/*
================
idMath::ASin64
================
*/
double idMath::ASin64( double a ) {
	if ( a <= -1.0 ) {
		return -HALF_PI_64;
	}
	if ( a >= 1.0 ) {
		return HALF_PI_64;
	}
	return ATan64( a, sqrt( ( 1.0 - a ) * ( 1.0 + a ) ) );
}

/*
================
idMath::ACos64
================
*/
double idMath::ACos64( double a ) {
	if ( a <= -1.0 ) {
		return PI_64;
	}
	if ( a >= 1.0 ) {
		return 0.0;
	}
	return ATan64( sqrt( ( 1.0 - a ) * ( 1.0 + a ) ), a );
}
