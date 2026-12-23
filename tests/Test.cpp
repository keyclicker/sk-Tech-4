#include "../idlib/precompiled.h"

#include "Test.h"

idTest *	idTest::first = nullptr;
int			idTest::numFailed = 0;

/*
================
idTest::idTest
================
*/
idTest::idTest( const char *name, function_t function )
	: name( name ), function( function ), next( first ) {
	first = this;
}

/*
================
idTest::Run
================
*/
int idTest::Run( const char *prefix ) {
	int numRun = 0;

	for ( const idTest *test = first; test; test = test->next ) {
		if ( idStr::Cmpn( test->name, prefix, strlen( prefix ) ) != 0 ) {
			continue;
		}

		printf( "%s\n", test->name );
		test->function();
		numRun++;
	}

	return numRun > 0 ? numFailed : -1;
}

/*
================
idTest::Fail
================
*/
void idTest::Fail( const char *file, int line, const char *what ) {
	printf( "%s:%d: failed: %s\n", file, line, what );
	numFailed++;
}

/*
================
idTest::Near
================
*/
void idTest::Near( const char *file, int line, const char *what,
		double actual, double expected, double epsilon ) {
	// written so that a NaN fails
	if ( !( fabs( actual - expected ) <= epsilon ) ) {
		Fail( file, line, va( "%s is %.9g, not %.9g", what,
			actual, expected ) );
	}
}

/*
================
idTest::ToText

Hex next to the number: digests, bits and flags read better this way
================
*/
idStr idTest::ToText( const idStr &value ) {
	return va( "\"%s\"", value.c_str() );
}

idStr idTest::ToText( const char *value ) {
	return va( "\"%s\"", value );
}

idStr idTest::ToText( double value ) {
	return va( "%.9g (%a)", value, value );
}

idStr idTest::ToText( long long value ) {
	return va( "%lld (0x%llx)", value, value );
}

/*
================
idTestDigest::Add
================
*/
idTestDigest &idTestDigest::Add( const char *string ) {
	return Add( string, idStr::Length( string ) + 1 );
}

/*
================
idTestDigest::Get
================
*/
unsigned int idTestDigest::Get() const {
	return CRC32_BlockChecksum( data.Ptr(), data.Num() );
}

int main( int argc, char **argv ) {
	idLib::Init();
	const int numFailed = idTest::Run( argc > 1 ? argv[1] : "" );
	idLib::ShutDown();

	return numFailed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
