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

int main( int argc, char **argv ) {
	idLib::Init();
	const int numFailed = idTest::Run( argc > 1 ? argv[1] : "" );
	idLib::ShutDown();

	return numFailed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
