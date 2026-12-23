#include <cstdio>
#include <cstdlib>

#include <dlfcn.h>

// Load a game module the way the engine does, with every symbol resolved
int main( int argc, char **argv ) {
	if ( argc != 2 ) {
		return EXIT_FAILURE;
	}

	void *module = dlopen( argv[1], RTLD_NOW );
	if ( !module || !dlsym( module, "GetGameAPI" ) ) {
		printf( "%s\n", dlerror() );
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}
