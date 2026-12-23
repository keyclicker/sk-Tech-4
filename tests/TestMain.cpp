#include "../idlib/precompiled.h"

#include "Test.h"

int main( int argc, char **argv ) {
	idLib::Init();
	const int numFailed = idTest::Run( argc > 1 ? argv[1] : "" );
	idLib::ShutDown();

	return numFailed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
