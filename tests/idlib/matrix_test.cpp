#include "../../idlib/precompiled.h"

#include "../Test.h"

/*
==============================================================================

    Matrices and the solvers on top of them

    A result is checked against its definition, with a tolerance, and pinned
    bit for bit as well: the ragdolls and vehicles are simulated with this,
    and there is nothing in it but IEEE arithmetic and square roots.

==============================================================================
*/

/*
================
PositiveDefinite

A symmetric matrix that every factorization can handle.

Matrices and vectors of any size are assigned here, not initialized with one
another: they have no copy constructor
================
*/
static idMatX PositiveDefinite( int size, int seed = 0 ) {
	idMatX random, diagonal, m;

	random.Random( size, size, seed, -1.0f, 1.0f );
	diagonal.Identity( size, size );
	m = random * random.Transpose() + diagonal;
	return m;
}

/*
================
RandomVector
================
*/
static idVecX RandomVector( int size, int seed ) {
	idVecX v;

	v.Random( size, seed, -1.0f, 1.0f );
	return v;
}

/*
================
Column
================
*/
static idVecX Column( const idMatX &m, int column ) {
	idVecX v( m.GetNumRows() );

	for ( int i = 0; i < m.GetNumRows(); i++ ) {
		v[i] = m[i][column];
	}
	return v;
}

/*
================
AddMatrix
================
*/
static void AddMatrix( idTestDigest &digest, const idMatX &m ) {
	digest.Add( m.ToFloatPtr(), m.GetNumRows() * m.GetNumColumns() );
}

/*
==============================================================================

    Small matrices

==============================================================================
*/

/*
================
CheckSmallMatrix
================
*/
template<typename type>
static uint32_t CheckSmallMatrix( int seed ) {
	idTestDigest  digest;
	idRandom      random( seed );
	type          m;
	constexpr int size = sizeof( type ) / sizeof( m[0] );

	for ( int n = 0; n < 20; n++ ) {
		for ( int i = 0; i < size; i++ ) {
			for ( int j = 0; j < size; j++ ) {
				m[i][j] = random.CRandomFloat() + ( i == j ? 3.0f : 0.0f );
			}
		}

		const type inverse = m.Inverse();
		const type fast = m.InverseFast();
		CHECK( ( m * inverse ).IsIdentity( 1e-4f ) );
		CHECK( ( fast * m ).IsIdentity( 1e-4f ) );
		CHECK_NEAR( m.Determinant() * inverse.Determinant(), 1.0f, 1e-3f );
		CHECK( m.Transpose().Transpose() == m );
		CHECK( ( m + m.Transpose() ).IsSymmetric() );

		// the side a vector is on makes no difference
		const auto row = m[0];
		CHECK_EQ( idTestDigest().Add( m * row ).Get(),
			idTestDigest().Add( row * m ).Get() );

		digest.Add( inverse.ToFloatPtr(), size * size );
		digest.Add( fast.ToFloatPtr(), size * size );
		digest.Add( m.Determinant() ).Add( m.Trace() ).Add( m * row );
	}

	m.Zero();
	CHECK( !m.InverseSelf() );
	m.Identity();
	CHECK( m.IsDiagonal() && m.IsIdentity() );
	return digest.Get();
}

TEST( matrix, Small ) {
	CHECK_EQ( CheckSmallMatrix<idMat2>( 2 ), 0x3485ebd3 );
	CHECK_EQ( CheckSmallMatrix<idMat3>( 3 ), 0xb6bb705 );
	CHECK_EQ( CheckSmallMatrix<idMat4>( 4 ), 0xab05643e );
	CHECK_EQ( CheckSmallMatrix<idMat5>( 5 ), 0x29f70f60 );
	CHECK_EQ( CheckSmallMatrix<idMat6>( 6 ), 0x639085a8 );
}

// the order of the elements in memory, saves and the renderer depend on it
TEST( matrix, Layout ) {
	const idMat3 m( 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f );

	CHECK( m[1] == idVec3( 4.0f, 5.0f, 6.0f ) );
	CHECK_EQ( m.ToFloatPtr()[5], 6.0f );

	// a vector is a row for a matrix of 3 and a column for all the others,
	// so one becomes the other with a transpose
	CHECK( m * idVec3( 1.0f, 0.0f, 0.0f ) == m[0] );
	CHECK( m.ToMat4() * idVec3( 1.0f, 0.0f, 0.0f ) == m[0] );
	CHECK_EQ( m.ToMat4()[1][0], 2.0f );
	CHECK( m * m
		== idMat3( 30.0f, 36.0f, 42.0f, 66.0f, 81.0f, 96.0f, 102.0f, 126.0f,
			150.0f ) );
	CHECK( m.TransposeMultiply( m ) == m.Transpose() * m );

	const idMat4 moved( mat3_identity, idVec3( 1.0f, 2.0f, 3.0f ) );
	CHECK_EQ( moved[0][3], 1.0f );
	CHECK( moved * vec3_origin == idVec3( 1.0f, 2.0f, 3.0f ) );
}

TEST( matrix, OrthoNormalize ) {
	idMat3 m( 2.0f, 0.1f, 0.0f, 0.0f, 3.0f, 0.2f, 0.3f, 0.0f, 1.0f );

	m.OrthoNormalizeSelf();
	CHECK( ( m * m.Transpose() ).IsIdentity( 1e-5f ) );
	CHECK( !m.IsRotated() == m.IsIdentity() );

	// a tensor of inertia turns with the body: x becomes y
	const idMat3 inertia(
		2.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 4.0f );
	const idMat3 turn( 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f );
	CHECK( inertia.InertiaRotate( turn )
		== idMat3( 3.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 4.0f ) );

	// and grows away from the center of mass
	const idVec3 away( 1.0f, 2.0f, 0.0f );
	const idMat3 moved = inertia.InertiaTranslate( 10.0f, vec3_origin, away );
	CHECK( moved
		== idMat3(
			42.0f, -20.0f, 0.0f, -20.0f, 13.0f, 0.0f, 0.0f, 0.0f, 54.0f ) );
	CHECK( moved.InertiaTranslate( 10.0f, away, -away ) == inertia );
}

/*
==============================================================================

    Matrices of any size

==============================================================================
*/

TEST( matrix, Shapes ) {
	idMatX m;

	m.Random( 4, 6, 1, -1.0f, 1.0f );
	idTestDigest digest;
	AddMatrix( digest, m );

	idMatX square;
	square = m * m.Transpose();
	CHECK_EQ( square.GetNumRows(), 4 );
	CHECK( square.IsSymmetric() );
	AddMatrix( digest, square );
	AddMatrix( digest, m.Transpose().TransposeMultiply( m.Transpose() ) );

	const idVecX x = RandomVector( 6, 2 );
	digest.Add( ( m * x ).ToFloatPtr(), 4 );
	digest.Add( m.TransposeMultiply( m * x ).ToFloatPtr(), 6 );

	m.SwapRows( 0, 3 ).SwapColumns( 1, 5 );
	m.RemoveRow( 1 ).RemoveColumn( 0 );
	CHECK_EQ( m.GetNumRows(), 3 );
	CHECK_EQ( m.GetNumColumns(), 5 );
	AddMatrix( digest, m );

	m.ChangeSize( 6, 6, true );
	CHECK_EQ( m[5][5], 0.0f );
	AddMatrix( digest, m );
	square.SquareSubMatrix( m, 3 );
	square.RemoveRowColumn( 1 );
	AddMatrix( digest, square );
	CHECK_EQ( digest.Get(), 0xde869419 );
}

TEST( matrix, Properties ) {
	const idMatX m = PositiveDefinite( 5 );
	CHECK( m.IsPositiveDefinite() );
	CHECK( m.IsSymmetricPositiveDefinite() );
	CHECK( m.IsPositiveSemiDefinite() );
	CHECK( m.IsPMatrix() );
	CHECK( !m.IsZMatrix() );
	CHECK( !m.IsOrthogonal() );

	const idMatX negative = m * -1.0f;
	CHECK( !negative.IsPositiveDefinite() );
	CHECK( !negative.IsPositiveSemiDefinite() );

	idMatX identity;
	identity.Identity( 5, 5 );
	CHECK( identity.IsOrthonormal() );
	CHECK( identity.IsZMatrix() );
	CHECK( identity.IsTriDiagonal() );
	CHECK_EQ( identity.Trace(), 5.0f );
	CHECK_EQ( ( identity * 2.0f ).Determinant(), 32.0f );
}

/*
================
CheckSolution
================
*/
static void CheckSolution(
	const idMatX &m, const idVecX &x, const idVecX &b, idTestDigest &digest ) {
	CHECK( ( m * x ).Compare( b, 1e-3f ) );
	digest.Add( x.ToFloatPtr(), x.GetSize() );
}

/*
================
CheckInverse
================
*/
static void CheckInverse(
	const idMatX &m, const idMatX &inverse, idTestDigest &digest ) {
	CHECK( ( m * inverse ).IsIdentity( 1e-2f ) );
	AddMatrix( digest, inverse );
}

// every way to solve a system there is, for the sizes the physics uses
TEST( matrix, Factorizations ) {
	idTestDigest lu, qr, svd, cholesky, ldlt;

	for ( int size = 1; size <= 12; size++ ) {
		const idMatX m = PositiveDefinite( size, size );
		const idVecX b = RandomVector( size, size + 1 );
		idMatX       f, g, inverse, product;
		idVecX       x( size ), c( size ), d( size );
		int          index[12];
		float        determinant;

		inverse.SetSize( size, size );
		product.SetSize( size, size );

		f = m;
		CHECK( f.LU_Factor( index, &determinant ) );
		CHECK_NEAR( determinant / m.Determinant(), 1.0f, 1e-3f );
		f.LU_MultiplyFactors( product, index );
		CHECK( product.Compare( m, 1e-4f ) );
		f.LU_Solve( x, b, index );
		CheckSolution( m, x, b, lu );
		f.LU_Inverse( inverse, index );
		CheckInverse( m, inverse, lu );

		f = m;
		CHECK( f.QR_Factor( c, d ) );
		f.QR_UnpackFactors( product, g, c, d );
		CHECK( ( product * g ).Compare( m, 1e-4f ) );
		f.QR_MultiplyFactors( product, c, d );
		CHECK( product.Compare( m, 1e-4f ) );
		f.QR_Solve( x, b, c, d );
		CheckSolution( m, x, b, qr );
		f.QR_Inverse( inverse, c, d );
		CheckInverse( m, inverse, qr );

		f = m;
		g.Zero( size, size );
		CHECK( f.SVD_Factor( c, g ) );
		f.SVD_MultiplyFactors( product, c, g );
		CHECK( product.Compare( m, 1e-4f ) );
		f.SVD_Solve( x, b, c, g );
		CheckSolution( m, x, b, svd );
		f.SVD_Inverse( inverse, c, g );
		CheckInverse( m, inverse, svd );

		f = m;
		CHECK( f.Cholesky_Factor() );
		f.Cholesky_MultiplyFactors( product );
		CHECK( product.Compare( m, 1e-4f ) );
		f.Cholesky_Solve( x, b );
		CheckSolution( m, x, b, cholesky );
		f.Cholesky_Inverse( inverse );
		CheckInverse( m, inverse, cholesky );

		f = m;
		CHECK( f.LDLT_Factor() );
		f.LDLT_MultiplyFactors( product );
		CHECK( product.Compare( m, 1e-4f ) );
		f.LDLT_Solve( x, b );
		CheckSolution( m, x, b, ldlt );
		f.LDLT_Inverse( inverse );
		CheckInverse( m, inverse, ldlt );
	}

	CHECK_EQ( lu.Get(), 0x3f194ac8 );
	CHECK_EQ( qr.Get(), 0xbbe146c9 );
	CHECK_EQ( svd.Get(), 0x7137a672 );
	CHECK_EQ( cholesky.Get(), 0xebb618d3 );
	CHECK_EQ( ldlt.Get(), 0x21ea1644 );
}

// each owns its memory, whatever the original was on
TEST( matrix, Copies ) {
	idMatX m( 3, 3 );
	idVecX v( 5 );
	m.Random( 1 );
	v.Random( 2 );

	alignas( 16 ) float data[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
	const idVecX        onData( 4, data );
	const idVecX        copies[3] = { v, onData, v * 2.0f };
	const idMatX        same = m, twice = m * 2.0f;
	data[0] = 5.0f;

	CHECK( copies[0] == v );
	CHECK_EQ( copies[1][0], 1.0f );
	CHECK_EQ( copies[2][4], v[4] * 2.0f );
	CHECK( same == m );
	CHECK_EQ( twice[2][2], m[2][2] * 2.0f );

	const float *memory = v.ToFloatPtr();
	const idVecX moved = std::move( v );
	CHECK( moved.ToFloatPtr() == memory );
	// NOLINTNEXTLINE(bugprone-use-after-move): empty is what is promised
	CHECK_EQ( v.GetSize(), 0 );
}

TEST( matrix, Singular ) {
	idMatX m, zero;
	idVecX c( 3 ), d( 3 );
	int    index[3];

	zero.Zero( 3, 3 );
	m = zero;
	CHECK( !m.LU_Factor( index ) );
	m = zero;
	CHECK( !m.QR_Factor( c, d ) );
	m = zero;
	CHECK( !m.Cholesky_Factor() );
	m = zero;
	CHECK( !m.LDLT_Factor() );
	m = zero;
	CHECK( !m.Inverse_GaussJordan() );
}

TEST( matrix, Inverses ) {
	const idMatX m = PositiveDefinite( 7 );
	const idVecX b = RandomVector( 7, 1 );
	idTestDigest digest;
	idMatX       inverse, triangle;
	idVecX       x( 7 );

	inverse = m;
	CHECK( inverse.Inverse_GaussJordan() );
	CheckInverse( m, inverse, digest );
	inverse.Inverse_Solve( x, b );
	CheckSolution( m, x, b, digest );

	triangle = m;
	triangle.ClearUpperTriangle();
	inverse = triangle;
	CHECK( inverse.LowerTriangularInverse() );
	CheckInverse( triangle, inverse, digest );

	triangle = m;
	triangle.ClearLowerTriangle();
	inverse = triangle;
	CHECK( inverse.UpperTriangularInverse() );
	CheckInverse( triangle, inverse, digest );

	triangle = m;
	triangle.TriDiagonal_ClearTriangles();
	inverse.SetSize( 7, 7 );
	triangle.TriDiagonal_Inverse( inverse );
	CheckInverse( triangle, inverse, digest );
	CHECK( triangle.TriDiagonal_Solve( x, b ) );
	CheckSolution( triangle, x, b, digest );

	CHECK_EQ( digest.Get(), 0x40f81a61 );
}

/*
==============================================================================

    Updates of a factored matrix, without factoring it once more

    The physics adds and removes the constraints of a body one by one.
    idMatX::Test is where these come from.

==============================================================================
*/

/*
================
idUpdates

What happens to a matrix, and vectors for it. The increment is a real row of
a bigger matrix: the result has to stay positive definite
================
*/
struct idUpdates {
	static const int size = 6;

	idMatX original;
	idVecX v, w;       // for all of the matrix
	idVecX grow;       // row and column to add
	idVecX noDiagonal; // zero, the diagonal is in grow

	idUpdates() {
		const idMatX bigger = PositiveDefinite( size + 1 );

		original.SquareSubMatrix( bigger, size );
		v = RandomVector( size, 1 );
		w = RandomVector( size, 2 );
		grow = Column( bigger, size );
		noDiagonal.Zero( size + 1 );
		for ( int i = 0; i < size; i++ ) {
			noDiagonal[i] = grow[i];
		}
	}

	// small: a change of a row must not make the matrix indefinite
	idVecX Row( int r ) const {
		idVecX row;
		row = RandomVector( size, r + 3 );
		row *= 0.1f;
		return row;
	}

	idVecX RowWithoutDiagonal( int r ) const {
		idVecX row = Row( r );
		row[r] = 0.0f;
		return row;
	}
};

TEST( matrix, InverseUpdates ) {
	const idUpdates u;
	const int       size = idUpdates::size;
	idTestDigest    digest;
	idMatX          changed, inverse, first;

	first = u.original;
	CHECK( first.Inverse_GaussJordan() );

	changed = u.original;
	changed.Update_RankOne( u.v, u.w, 0.5f );
	inverse = first;
	CHECK( inverse.Inverse_UpdateRankOne( u.v, u.w, 0.5f ) );
	CheckInverse( changed, inverse, digest );

	changed = u.original;
	changed.Update_Increment( u.grow, u.noDiagonal );
	inverse = first;
	CHECK( inverse.Inverse_UpdateIncrement( u.grow, u.noDiagonal ) );
	CheckInverse( changed, inverse, digest );

	for ( int r = 0; r < size; r++ ) {
		changed = u.original;
		changed.Update_RowColumn( u.Row( r ), u.RowWithoutDiagonal( r ), r );
		inverse = first;
		CHECK( inverse.Inverse_UpdateRowColumn(
			u.Row( r ), u.RowWithoutDiagonal( r ), r ) );
		CheckInverse( changed, inverse, digest );

		changed = u.original;
		changed.Update_Decrement( r );
		inverse = first;
		CHECK( inverse.Inverse_UpdateDecrement(
			Column( u.original, r ), Column( u.original, r ), r ) );
		CheckInverse( changed, inverse, digest );
	}
	CHECK_EQ( digest.Get(), 0x8b25efb1 );
}

/*
================
CheckLU
================
*/
static void CheckLU( const idMatX &m, const idMatX &factors, const int *index,
	idTestDigest &digest ) {
	idMatX product( m.GetNumRows(), m.GetNumRows() );

	factors.LU_MultiplyFactors( product, index );
	CHECK( product.Compare( m, 1e-3f ) );
	AddMatrix( digest, factors );
}

TEST( matrix, LUUpdates ) {
	const idUpdates u;
	const int       size = idUpdates::size;
	idTestDigest    digest;
	idMatX          changed, factors;
	int             index[size + 1];

	changed = u.original;
	changed.Update_RankOne( u.v, u.w, 0.5f );
	factors = u.original;
	CHECK( factors.LU_Factor( index ) );
	CHECK( factors.LU_UpdateRankOne( u.v, u.w, 0.5f, index ) );
	CheckLU( changed, factors, index, digest );

	changed = u.original;
	changed.Update_Increment( u.grow, u.noDiagonal );
	factors = u.original;
	CHECK( factors.LU_Factor( index ) );
	CHECK( factors.LU_UpdateIncrement( u.grow, u.noDiagonal, index ) );
	CheckLU( changed, factors, index, digest );

	for ( int r = 0; r < size; r++ ) {
		changed = u.original;
		changed.Update_RowColumn( u.Row( r ), u.RowWithoutDiagonal( r ), r );
		factors = u.original;
		CHECK( factors.LU_Factor( index ) );
		CHECK( factors.LU_UpdateRowColumn(
			u.Row( r ), u.RowWithoutDiagonal( r ), r, index ) );
		CheckLU( changed, factors, index, digest );

		changed = u.original;
		changed.Update_Decrement( r );
		factors = u.original;
		CHECK( factors.LU_Factor( index ) );
		CHECK( factors.LU_UpdateDecrement( Column( u.original, r ),
			Column( u.original, r ), Column( u.original, index[r] ), r,
			index ) );
		CheckLU( changed, factors, index, digest );
	}
	CHECK_EQ( digest.Get(), 0x9e79e4a0 );
}

TEST( matrix, QRUpdates ) {
	const idUpdates u;
	const int       size = idUpdates::size;
	idTestDigest    digest;
	idMatX          changed, factors, q, r;
	idVecX          c( size ), d( size );

	const auto factor = [&]() {
		factors = u.original;
		CHECK( factors.QR_Factor( c, d ) );
		factors.QR_UnpackFactors( q, r, c, d );
	};
	const auto check = [&]() {
		CHECK( ( q * r ).Compare( changed, 1e-3f ) );
		AddMatrix( digest, q );
		AddMatrix( digest, r );
	};

	changed = u.original;
	changed.Update_RankOne( u.v, u.w, 0.5f );
	factor();
	CHECK( q.QR_UpdateRankOne( r, u.v, u.w, 0.5f ) );
	check();

	changed = u.original;
	changed.Update_Increment( u.grow, u.noDiagonal );
	factor();
	CHECK( q.QR_UpdateIncrement( r, u.grow, u.noDiagonal ) );
	check();

	for ( int i = 0; i < size; i++ ) {
		changed = u.original;
		changed.Update_RowColumn( u.Row( i ), u.RowWithoutDiagonal( i ), i );
		factor();
		CHECK( q.QR_UpdateRowColumn(
			r, u.Row( i ), u.RowWithoutDiagonal( i ), i ) );
		check();

		changed = u.original;
		changed.Update_Decrement( i );
		factor();
		CHECK( q.QR_UpdateDecrement(
			r, Column( u.original, i ), Column( u.original, i ), i ) );
		check();
	}
	CHECK_EQ( digest.Get(), 0x3e0612c7 );
}

TEST( matrix, CholeskyUpdates ) {
	const idUpdates u;
	const int       size = idUpdates::size;
	idTestDigest    digest;
	idMatX          changed, factors, product;

	// what is left of the original in the upper triangle changes nothing
	const auto factor = [&]() {
		factors = u.original;
		CHECK( factors.Cholesky_Factor() );
	};
	const auto check = [&]() {
		product.SetSize( changed.GetNumRows(), changed.GetNumRows() );
		factors.Cholesky_MultiplyFactors( product );
		CHECK( product.Compare( changed, 1e-3f ) );
		factors.ClearUpperTriangle();
		AddMatrix( digest, factors );
	};

	changed = u.original;
	changed.Update_RankOneSymmetric( u.v, 0.5f );
	factor();
	CHECK( factors.Cholesky_UpdateRankOne( u.v, 0.5f ) );
	check();

	changed = u.original;
	changed.Update_IncrementSymmetric( u.grow );
	factor();
	CHECK( factors.Cholesky_UpdateIncrement( u.grow ) );
	check();

	for ( int r = 0; r < size; r++ ) {
		changed = u.original;
		changed.Update_RowColumnSymmetric( u.Row( r ), r );
		factor();
		CHECK( factors.Cholesky_UpdateRowColumn( u.Row( r ), r ) );
		check();

		changed = u.original;
		changed.Update_Decrement( r );
		factor();
		CHECK( factors.Cholesky_UpdateDecrement( Column( u.original, r ), r ) );
		check();
	}
	CHECK_EQ( digest.Get(), 0xbd0da155 );
}

TEST( matrix, LDLTUpdates ) {
	const idUpdates u;
	const int       size = idUpdates::size;
	idTestDigest    digest;
	idMatX          changed, factors, product;

	const auto factor = [&]() {
		factors = u.original;
		CHECK( factors.LDLT_Factor() );
	};
	const auto check = [&]() {
		product.SetSize( changed.GetNumRows(), changed.GetNumRows() );
		factors.LDLT_MultiplyFactors( product );
		CHECK( product.Compare( changed, 1e-3f ) );
		factors.ClearUpperTriangle();
		AddMatrix( digest, factors );
	};

	changed = u.original;
	changed.Update_RankOneSymmetric( u.v, 0.5f );
	factor();
	CHECK( factors.LDLT_UpdateRankOne( u.v, 0.5f ) );
	check();

	changed = u.original;
	changed.Update_IncrementSymmetric( u.grow );
	factor();
	CHECK( factors.LDLT_UpdateIncrement( u.grow ) );
	check();

	for ( int r = 0; r < size; r++ ) {
		changed = u.original;
		changed.Update_RowColumnSymmetric( u.Row( r ), r );
		factor();
		CHECK( factors.LDLT_UpdateRowColumn( u.Row( r ), r ) );
		check();

		changed = u.original;
		changed.Update_Decrement( r );
		factor();
		CHECK( factors.LDLT_UpdateDecrement( Column( u.original, r ), r ) );
		check();
	}
	CHECK_EQ( digest.Get(), 0x948ec4fe );
}

/*
==============================================================================

    Eigenvalues

==============================================================================
*/

/*
================
CheckEigen

The columns of vectors are the eigenvectors
================
*/
static void CheckEigen( const idMatX &m, const idMatX &vectors,
	const idVecX &values, idTestDigest &digest ) {
	idMatX scaled;

	scaled = vectors;
	for ( int i = 0; i < m.GetNumRows(); i++ ) {
		for ( int j = 0; j < m.GetNumRows(); j++ ) {
			scaled[i][j] *= values[j];
		}
	}
	CHECK( ( m * vectors ).Compare( scaled, 1e-3f ) );
	AddMatrix( digest, vectors );
	digest.Add( values.ToFloatPtr(), values.GetSize() );
}

TEST( matrix, Eigen ) {
	const int    size = 6;
	const idMatX m = PositiveDefinite( size );
	idTestDigest digest;
	idMatX       vectors, triDiagonal;
	idVecX       values( size ), imaginary( size );

	triDiagonal = m;
	triDiagonal.TriDiagonal_ClearTriangles();
	vectors = triDiagonal;
	CHECK( vectors.Eigen_SolveSymmetricTriDiagonal( values ) );
	CheckEigen( triDiagonal, vectors, values, digest );

	vectors = m;
	CHECK( vectors.Eigen_SolveSymmetric( values ) );
	CheckEigen( m, vectors, values, digest );
	vectors.Eigen_SortIncreasing( values );
	CheckEigen( m, vectors, values, digest );
	CHECK( values[0] < values[size - 1] );
	vectors.Eigen_SortDecreasing( values );
	CheckEigen( m, vectors, values, digest );
	CHECK( values[0] > values[size - 1] );

	vectors = m;
	CHECK( vectors.Eigen_Solve( values, imaginary ) );
	CheckEigen( m, vectors, values, digest );
	for ( int i = 0; i < size; i++ ) {
		CHECK_NEAR( imaginary[i], 0.0f, 1e-5f );
	}
	CHECK_EQ( digest.Get(), 0x7cc996f4 );
}

/*
==============================================================================

    Linear complementarity: the forces of contacts

==============================================================================
*/

/*
================
CheckLCP

See Lcp.h for the three cases
================
*/
static void CheckLCP( const idMatX &m, const idVecX &x, const idVecX &b,
	const idVecX &lo, const idVecX &hi ) {
	const idVecX t = m * x - b;

	for ( int i = 0; i < x.GetSize(); i++ ) {
		CHECK( x[i] >= lo[i] - 1e-4f && x[i] <= hi[i] + 1e-4f );
		if ( x[i] > lo[i] + 1e-4f ) {
			CHECK( t[i] < 1e-3f );
		}
		if ( x[i] < hi[i] - 1e-4f ) {
			CHECK( t[i] > -1e-3f );
		}
	}
}

/*
================
SolveLCPs
================
*/
static uint32_t SolveLCPs( idLCP *solver ) {
	idTestDigest digest;
	int          numBounded = 0;

	for ( int size = 1; size <= 16; size++ ) {
		const idMatX m = PositiveDefinite( size, size );
		idVecX       b = RandomVector( size, size + 1 );
		idVecX       x( size ), lo( size ), hi( size );

		b *= 3.0f;

		// no bounds, a contact that only pushes, and friction with a limit
		for ( int i = 0; i < size; i++ ) {
			lo[i] = i % 3 == 0 ? -idMath::INFINITY : i % 3 == 1 ? 0.0f : -0.2f;
			hi[i] = i % 3 == 2 ? 0.2f : idMath::INFINITY;
		}
		CHECK( solver->Solve( m, x, b, lo, hi ) );
		CheckLCP( m, x, b, lo, hi );
		digest.Add( x.ToFloatPtr(), size );

		for ( int i = 0; i < size; i++ ) {
			numBounded += x[i] == lo[i] || x[i] == hi[i];
		}

		// The limit of friction is a part of another force: of what it was
		// when friction was solved, it changes once more after that
		int boxIndex[16];
		for ( int i = 0; i < size; i++ ) {
			boxIndex[i] = i % 3 == 2 ? i - 1 : -1;
		}
		CHECK( solver->Solve( m, x, b, lo, hi, boxIndex ) );
		digest.Add( x.ToFloatPtr(), size );
	}

	CHECK( numBounded > 20 );
	delete solver;
	return digest.Get();
}

TEST( matrix, LCP ) {
	CHECK_EQ( SolveLCPs( idLCP::AllocSquare() ), 0x8d44573f );
	CHECK_EQ( SolveLCPs( idLCP::AllocSymmetric() ), 0xf9774dba );
}

/*
==============================================================================

    Ordinary differential equations

==============================================================================
*/

/*
================
Spring
================
*/
static void Spring( const float t, const void *userData, const float *state,
	float *derivatives ) {
	derivatives[0] = state[1];
	derivatives[1] = -state[0];
}

/*
================
SwingSpring

One second from the far end. The place is the cosine of the time
================
*/
template<typename type>
static float SwingSpring( idTestDigest &digest ) {
	type  solver( 2, Spring, nullptr );
	float state[2] = { 1.0f, 0.0f }, next[2];

	for ( int i = 0; i < 64; i++ ) {
		solver.Evaluate( state, next, i / 64.0f, ( i + 1 ) / 64.0f );
		state[0] = next[0];
		state[1] = next[1];
	}
	digest.Add( state, 2 );
	return state[0];
}

TEST( matrix, ODE ) {
	const float  exact = 0.5403023f;
	idTestDigest digest;

	CHECK_NEAR( SwingSpring<idODE_Euler>( digest ), exact, 1e-2f );
	CHECK_NEAR( SwingSpring<idODE_Midpoint>( digest ), exact, 1e-4f );
	CHECK_NEAR( SwingSpring<idODE_RK4>( digest ), exact, 1e-5f );
	CHECK_EQ( digest.Get(), 0x2441b5fb );

	// tells how far to go next. It has no reason to be slow here
	CHECK_NEAR( SwingSpring<idODE_RK4Adaptive>( digest ), exact, 1e-5f );
	const float       state[2] = { 0.6f, 0.8f };
	float             next[2];
	idODE_RK4Adaptive solver( 2, Spring, nullptr );
	CHECK_EQ( solver.Evaluate( state, next, 0.0f, 0.25f ), 1.0f );
}
