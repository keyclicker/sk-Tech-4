#ifndef __TEST_H__
#define __TEST_H__

#include <type_traits>

/*
==============================================================================

    Tests

    A test is a function that registers itself. The program runs the tests
    whose name starts with its argument, ctest runs it once per group.

==============================================================================
*/

class idTest {
public:
	using function_t = void ( * )();

	idTest( const char *name, function_t function );

	// run the tests whose name starts with prefix,
	// return the number of failures or -1 if there are none
	static int Run( const char *prefix );

	// report a failed check and keep going
	static void Fail( const char *file, int line, const char *what );

	// report values that are not the same, and what they are
	template<class type, class expected_t>
	static void Equal( const char *file, int line, const char *what,
		const type &actual, const expected_t &expected );
	static void Near( const char *file, int line, const char *what,
		double actual, double expected, double epsilon );

private:
	const char *name;
	function_t  function;
	idTest     *next;

	static idTest *first;
	static int     numFailed;

	static idStr ToText( const idStr &value );
	static idStr ToText( const char *value );
	static idStr ToText( double value );
	static idStr ToText( long long value );
};

template<class type, class expected_t>
void idTest::Equal( const char *file, int line, const char *what,
	const type &actual, const expected_t &expected ) {
	// as numbers of one type, or as text
	using value_t = std::conditional_t<std::is_floating_point_v<type>, double,
		std::conditional_t<std::is_arithmetic_v<type> || std::is_enum_v<type>,
			long long, idStr>>;

	const value_t a = static_cast<value_t>( actual );
	const value_t b = static_cast<value_t>( expected );

	if ( !( a == b ) ) {
		Fail( file, line,
			va( "%s is %s, not %s", what, ToText( a ).c_str(),
				ToText( b ).c_str() ) );
	}
}

#define TEST( group, name )                        \
	static void Test_##group##_##name();           \
	static idTest test_##group##_##name(           \
		#group "." #name, Test_##group##_##name ); \
	static void Test_##group##_##name()

#define CHECK( x )                                  \
	do {                                            \
		if ( !( x ) ) {                             \
			idTest::Fail( __FILE__, __LINE__, #x ); \
		}                                           \
	} while ( 0 )

#define CHECK_EQ( actual, expected ) \
	idTest::Equal( __FILE__, __LINE__, #actual, actual, expected )

#define CHECK_NEAR( actual, expected, epsilon ) \
	idTest::Near( __FILE__, __LINE__, #actual, actual, expected, epsilon )

/*
==============================================================================

    A checksum of many values, to pin results too big to write down. The
    first change of a single bit changes it, so it is for exact arithmetic:
    no sin, pow or other functions that belong to the C library.

==============================================================================
*/

class idTestDigest {
public:
	template<class type>
	idTestDigest &Add( const type &value );
	template<class type>
	idTestDigest &Add( const type *values, int count );
	idTestDigest &Add( const char *string );

	unsigned int Get() const;

private:
	idList<byte> data;
};

template<class type>
idTestDigest &idTestDigest::Add( const type &value ) {
	return Add( &value, 1 );
}

template<class type>
idTestDigest &idTestDigest::Add( const type *values, int count ) {
	// the vectors are plain data, though they have an operator=
	static_assert( std::is_trivially_destructible_v<type> );
	static_assert( !std::is_pointer_v<type> );
	const byte *bytes = reinterpret_cast<const byte *>( values );

	for ( int i = 0; i < count * static_cast<int>( sizeof( type ) ); i++ ) {
		data.Append( bytes[i] );
	}
	return *this;
}

/*
==============================================================================

    What TestSystem.cpp lets the tests see and do

==============================================================================
*/

// how many warnings there were so far
int Test_NumWarnings();

// files of the test file system, which lives in memory
void Test_WriteFile( const char *name, const char *text );
const char *Test_ReadFile( const char *name );

#endif /* !__TEST_H__ */
