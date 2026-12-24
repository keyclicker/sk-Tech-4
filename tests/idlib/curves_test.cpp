#include "../../idlib/precompiled.h"

#include "../Test.h"

/*
==============================================================================

    Curves and interpolation

    Cameras, movers and view effects are made of these.

==============================================================================
*/

/*
================
AddPoints

Knots at uneven times
================
*/
static void AddPoints( idCurve<idVec3> &curve ) {
	curve.AddValue( 0.0f, idVec3( 0.0f, 0.0f, 0.0f ) );
	curve.AddValue( 100.0f, idVec3( 10.0f, 0.0f, 5.0f ) );
	curve.AddValue( 400.0f, idVec3( 20.0f, 20.0f, 0.0f ) );
	curve.AddValue( 250.0f, idVec3( 15.0f, 5.0f, -5.0f ) );
	curve.AddValue( 500.0f, idVec3( 0.0f, 30.0f, 10.0f ) );
	curve.AddValue( 700.0f, idVec3( -10.0f, 10.0f, 0.0f ) );
}

/*
================
Sample

Before the first knot, at the knots, between them and after the last
================
*/
static uint32_t Sample(
	const idCurve<idVec3> &curve, float from = -50.0f, float to = 750.0f ) {
	idTestDigest digest;

	for ( float time = from; time <= to; time += 12.5f ) {
		digest.Add( curve.GetCurrentValue( time ) );
		digest.Add( curve.GetCurrentFirstDerivative( time ) );
		digest.Add( curve.GetCurrentSecondDerivative( time ) );
	}
	return digest.Get();
}

/*
================
GoesThroughKnots
================
*/
static bool GoesThroughKnots( const idCurve<idVec3> &curve ) {
	for ( int i = 1; i < curve.GetNumValues(); i++ ) {
		const idVec3 value = curve.GetCurrentValue( curve.GetTime( i ) );
		if ( !value.Compare( curve.GetValue( i ), 1e-3f ) ) {
			return false;
		}
	}
	return true;
}

TEST( curves, Steps ) {
	idCurve<idVec3> curve;

	AddPoints( curve );
	CHECK_EQ( curve.GetNumValues(), 6 );
	CHECK_EQ( curve.GetTime( 2 ), 250.0f );
	CHECK( curve.GetCurrentValue( 100.0f ) == curve.GetValue( 1 ) );
	CHECK( curve.GetCurrentValue( 100.5f ) == curve.GetValue( 2 ) );
	CHECK( curve.GetCurrentValue( 1000.0f ) == curve.GetValue( 5 ) );
	CHECK( !curve.IsDone( 699.0f ) );
	CHECK( curve.IsDone( 700.0f ) );
}

TEST( curves, Beziers ) {
	idCurve_Bezier<idVec3>          bezier;
	idCurve_QuadraticBezier<idVec3> quadratic;
	idCurve_CubicBezier<idVec3>     cubic;

	AddPoints( bezier );
	CHECK( bezier.GetCurrentValue( 0.0f ) == bezier.GetValue( 0 ) );
	CHECK_EQ( Sample( bezier, 0.0f, 700.0f ), 0x593d881 );

	AddPoints( quadratic );
	for ( int i = 0; i < 3; i++ ) {
		quadratic.RemoveIndex( 3 );
	}
	CHECK( quadratic.GetCurrentValue( 0.0f ) == quadratic.GetValue( 0 ) );
	CHECK( quadratic.GetCurrentValue( 250.0f ) == quadratic.GetValue( 2 ) );
	CHECK_EQ( Sample( quadratic, 0.0f, 250.0f ), 0x41e7a9f );

	AddPoints( cubic );
	for ( int i = 0; i < 2; i++ ) {
		cubic.RemoveIndex( 4 );
	}
	CHECK( cubic.GetCurrentValue( 0.0f ) == cubic.GetValue( 0 ) );
	CHECK( cubic.GetCurrentValue( 400.0f ) == cubic.GetValue( 3 ) );
	CHECK_EQ( Sample( cubic, 0.0f, 400.0f ), 0x318f42ab );
}

/*
================
CheckSpline

A curve for each way it can end
================
*/
template<typename type>
static void CheckSpline( type &spline, uint32_t free, uint32_t clamped,
	uint32_t closed, float from = -50.0f, float to = 750.0f ) {
	AddPoints( spline );
	CHECK_EQ( Sample( spline, from, to ), free );
	spline.SetBoundaryType( idCurve_Spline<idVec3>::BT_CLAMPED );
	CHECK_EQ( Sample( spline, from, to ), clamped );
	spline.SetBoundaryType( idCurve_Spline<idVec3>::BT_CLOSED );
	spline.SetCloseTime( 150.0f );
	CHECK_EQ( Sample( spline, from, to ), closed );
}

TEST( curves, CatmullRom ) {
	idCurve_CatmullRomSpline<idVec3> spline;
	CheckSpline( spline, 0xa5b7a39d, 0xa6c11260, 0xb454a11e );
	CHECK( GoesThroughKnots( spline ) );
	CHECK( !spline.IsDone( 10000.0f ) );
}

TEST( curves, KochanekBartels ) {
	idCurve_KochanekBartelsSpline<idVec3> spline;
	spline.AddValue( 600.0f, idVec3( 0.0f, 0.0f, 40.0f ), 0.5f, -0.3f, 0.2f );
	CheckSpline( spline, 0x1cd2d2e8, 0x1cd2d2e8, 0xca4511a0, 12.5f, 700.0f );
	CHECK( GoesThroughKnots( spline ) );

	// the first and the last knot tell the tension outside
	const idVec3 before = spline.GetCurrentValue( -50.0f );
	const idVec3 after = spline.GetCurrentValue( 750.0f );
	CHECK( before.Length() < 100.0f );
	CHECK( after.Length() < 100.0f );
}

/*
================
IsSmooth

No steps in the place, the speed and the acceleration at a knot
================
*/
static bool IsSmooth( const idCurve<idVec3> &curve, float knot ) {
	const float before = knot - 0.01f, after = knot + 0.01f;

	return curve.GetCurrentValue( before ).Compare(
			   curve.GetCurrentValue( after ), 0.1f )
		&& curve.GetCurrentFirstDerivative( before ).Compare(
			curve.GetCurrentFirstDerivative( after ), 5e-3f )
		&& curve.GetCurrentSecondDerivative( before ).Compare(
			curve.GetCurrentSecondDerivative( after ), 1e-4f );
}

TEST( curves, NaturalCubic ) {
	using spline_t = idCurve_NaturalCubicSpline<idVec3>;
	spline_t spline;
	AddPoints( spline );

	for ( const auto type :
		{ spline_t::BT_FREE, spline_t::BT_CLAMPED, spline_t::BT_CLOSED } ) {
		spline.SetBoundaryType( type );
		spline.SetCloseTime( 150.0f );
		CHECK( GoesThroughKnots( spline ) );
		for ( int i = 1; i < 5; i++ ) {
			CHECK( IsSmooth( spline, spline.GetTime( i ) ) );
		}
	}

	// closed: back to the first knot, and smooth there too
	CHECK( IsSmooth( spline, 700.0f ) );
	CHECK( spline.GetCurrentValue( 850.0f ).Compare(
		spline.GetValue( 0 ), 1e-3f ) );
	CHECK( spline.GetCurrentFirstDerivative( 850.0f ).Compare(
		spline.GetCurrentFirstDerivative( 0.0f ), 1e-3f ) );

	// free: straight on after the end
	spline.SetBoundaryType( spline_t::BT_FREE );
	CHECK( IsSmooth( spline, 700.0f ) );
	CHECK( spline.GetCurrentSecondDerivative( 750.0f ) == vec3_origin );
}

// only near its points, but smooth. The game uses it for cameras
TEST( curves, UniformCubicBSpline ) {
	idCurve_UniformCubicBSpline<idVec3> spline;
	CheckSpline( spline, 0xee43f861, 0x72dafc12, 0xa5cccb46 );
	CHECK( !GoesThroughKnots( spline ) );
}

TEST( curves, NonUniformBSpline ) {
	idCurve_NonUniformBSpline<idVec3> spline;
	CheckSpline( spline, 0x72f6c245, 0xe65832b9, 0x1f42b449 );
	spline.SetOrder( 3 );
	CHECK_EQ( Sample( spline ), 0x2d181814 );
}

// a weight pulls the curve to a point, all the same is no weight at all
TEST( curves, NURBS ) {
	idCurve_NURBS<idVec3>             spline;
	idCurve_NonUniformBSpline<idVec3> plain;

	AddPoints( spline );
	AddPoints( plain );
	for ( float time = 0.0f; time < 700.0f; time += 50.0f ) {
		CHECK( spline.GetCurrentValue( time ).Compare(
			plain.GetCurrentValue( time ), 1e-4f ) );
	}

	const idVec3 far( 0.0f, 0.0f, 40.0f );
	const float  before = ( spline.GetCurrentValue( 600.0f ) - far ).Length();
	spline.AddValue( 600.0f, far, 5.0f );
	CHECK( ( spline.GetCurrentValue( 600.0f ) - far ).Length() < before );
	CHECK_EQ( Sample( spline ), 0x1d5101a3 );
}

TEST( curves, LengthAndSpeed ) {
	idCurve_CatmullRomSpline<idVec3> spline;

	// along a straight line all the lengths are known
	for ( int i = 0; i < 5; i++ ) {
		spline.AddValue( i * 100.0f, idVec3( i * 10.0f, 0.0f, 0.0f ) );
	}
	CHECK_NEAR( spline.GetLengthBetweenKnots( 0, 4 ), 40.0f, 1e-3f );
	CHECK_NEAR( spline.GetTimeForLength( 25.0f, 0.001f ), 250.0f, 0.1f );

	spline.Clear();
	AddPoints( spline );
	const float length = spline.GetLengthBetweenKnots( 0, 5 );
	spline.SetConstantSpeed( 1000.0f );
	CHECK_EQ( spline.GetTime( 5 ), 1000.0f );
	for ( int i = 1; i < 6; i++ ) {
		CHECK_NEAR( spline.GetLengthBetweenKnots( 0, i ),
			length * spline.GetTime( i ) / 1000.0f, 0.02f * length );
	}

	spline.MakeUniform( 500.0f );
	spline.ShiftTime( 50.0f );
	spline.Translate( idVec3( 0.0f, 0.0f, 100.0f ) );
	CHECK_EQ( spline.GetTime( 3 ), 350.0f );
	CHECK_EQ( spline.GetValue( 0 ).z, 100.0f );
}

/*
==============================================================================

    From one value to another

==============================================================================
*/

TEST( curves, Interpolate ) {
	idInterpolate<float> value;

	value.Init( 100.0f, 200.0f, 10.0f, 20.0f );
	CHECK_EQ( value.GetCurrentValue( 0.0f ), 10.0f );
	CHECK_EQ( value.GetCurrentValue( 200.0f ), 15.0f );
	CHECK_EQ( value.GetCurrentValue( 400.0f ), 20.0f );
	CHECK( !value.IsDone( 299.0f ) );
	CHECK( value.IsDone( 300.0f ) );

	// a new end is not seen until the time changes
	value.SetEndValue( 40.0f );
	CHECK_EQ( value.GetCurrentValue( 400.0f ), 20.0f );
	CHECK_EQ( value.GetCurrentValue( 401.0f ), 40.0f );
}

/*
================
SampleMove

A second, with a start and a stop
================
*/
template<typename type>
static uint32_t SampleMove( float accel, float decel, float eps ) {
	type         value;
	idTestDigest digest;

	value.Init( 1000.0f, accel, decel, 1000.0f, 10.0f, 30.0f );
	CHECK_NEAR( value.GetCurrentValue( 1000.0f ), 10.0f, eps );
	CHECK_NEAR( value.GetCurrentValue( 2000.0f ), 30.0f, eps );
	CHECK( value.IsDone( 2000.0f ) );

	float last = value.GetCurrentValue( 1000.0f );
	for ( float time = 1010.0f; time < 2000.0f; time += 10.0f ) {
		const float current = value.GetCurrentValue( time );
		CHECK( current >= last - eps );
		last = current;
		digest.Add( current ).Add( value.GetCurrentSpeed( time ) );
	}
	return digest.Get();
}

TEST( curves, AccelDecel ) {
	using linear = idInterpolateAccelDecelLinear<float>;
	CHECK_EQ( SampleMove<linear>( 0.0f, 0.0f, 1e-4f ), 0xb67f4510 );
	CHECK_EQ( SampleMove<linear>( 200.0f, 0.0f, 1e-4f ), 0x878a5d4d );
	CHECK_EQ( SampleMove<linear>( 200.0f, 300.0f, 1e-4f ), 0x4dc54b64 );
	CHECK_EQ( SampleMove<linear>( 900.0f, 600.0f, 1e-4f ), 0x5bfd9cbb );

	// sines are the same up to a tolerance only
	using sine = idInterpolateAccelDecelSine<float>;
	SampleMove<sine>( 0.0f, 0.0f, 1e-4f );
	SampleMove<sine>( 200.0f, 300.0f, 1e-4f );

	sine value;
	value.Init( 0.0f, 200.0f, 300.0f, 1000.0f, 0.0f, 100.0f );
	CHECK_NEAR( value.GetCurrentValue( 100.0f ), 4.852815f, 1e-3f );
	CHECK_NEAR( value.GetCurrentValue( 500.0f ), 51.715736f, 1e-3f );
	CHECK_NEAR( value.GetCurrentValue( 900.0f ), 96.670357f, 1e-3f );
}

TEST( curves, Extrapolate ) {
	static const struct {
		int   type;
		float quarter, end; // after 250 and 1000 ms
	} rows[] = {
		{ EXTRAPOLATION_NONE, 1.5f, 3.0f },
		{ EXTRAPOLATION_LINEAR, 4.0f, 13.0f },
		{ EXTRAPOLATION_ACCELLINEAR, 1.0f + 0.5f + 0.3125f, 8.0f },
		{ EXTRAPOLATION_DECELLINEAR, 1.0f + 0.5f + 2.1875f, 8.0f },
		{ EXTRAPOLATION_ACCELSINE, 2.038253f, 10.071068f },
		{ EXTRAPOLATION_DECELSINE, 4.20598f, 10.071068f },
	};
	for ( const auto &row : rows ) {
		idExtrapolate<float> value;

		// 2 a second to start with, and 10 more
		value.Init( 1000.0f, 1000.0f, 1.0f, 2.0f, 10.0f,
			static_cast<extrapolation_t>( row.type ) );
		CHECK_EQ( value.GetCurrentValue( 1000.0f ), 1.0f );
		CHECK_NEAR( value.GetCurrentValue( 1250.0f ), row.quarter, 1e-4f );
		CHECK_NEAR( value.GetCurrentValue( 2000.0f ), row.end, 1e-4f );
		CHECK_NEAR( value.GetCurrentValue( 3000.0f ), row.end, 1e-4f );
		CHECK( value.IsDone( 2000.0f ) );
	}

	idExtrapolate<float> endless;
	endless.Init( 0.0f, 1000.0f, 1.0f, 2.0f, 10.0f,
		static_cast<extrapolation_t>(
			EXTRAPOLATION_LINEAR | EXTRAPOLATION_NOSTOP ) );
	CHECK( !endless.IsDone( 1e6f ) );
	CHECK_NEAR( endless.GetCurrentValue( 2000.0f ), 25.0f, 1e-4f );
}
