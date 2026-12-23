#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

/*
==============================================================================

    The C library of the desktop, for WebAssembly

    The golden files come from x86-64 with glibc. Emscripten has musl, whose
    float functions round some results the other way, and whose qsort leaves
    equal elements in another order. A map is compiled differently for it,
    and after a few seconds so is a simulation. With these in place of
    musl's what is left to compare is the engine: 32 bits against 64.

    glibc rounds the exact result, and so does a detour through double. Only
    its sin and cos are off by one bit, for 1 in 70 numbers. Look here first
    if a new test fails on the web alone.

==============================================================================
*/

extern "C" {

float sinf( float a ) {
	return static_cast<float>( sin( static_cast<double>( a ) ) );
}

float cosf( float a ) {
	return static_cast<float>( cos( static_cast<double>( a ) ) );
}

float tanf( float a ) {
	return static_cast<float>( tan( static_cast<double>( a ) ) );
}

float asinf( float a ) {
	return static_cast<float>( asin( static_cast<double>( a ) ) );
}

float acosf( float a ) {
	return static_cast<float>( acos( static_cast<double>( a ) ) );
}

float atanf( float a ) {
	return static_cast<float>( atan( static_cast<double>( a ) ) );
}

float atan2f( float y, float x ) {
	return static_cast<float>(
		atan2( static_cast<double>( y ), static_cast<double>( x ) ) );
}

/*
================
qsort

equal elements stay in order
================
*/
void qsort( void *base, size_t num, size_t size,
	int ( *compare )( const void *, const void * ) ) {
	char *const             elements = static_cast<char *>( base );
	const std::vector<char> old( elements, elements + num * size );

	std::vector<const char *> order( num );
	for ( size_t i = 0; i < num; i++ ) {
		order[i] = old.data() + i * size;
	}

	std::stable_sort(
		order.begin(), order.end(), [compare]( const char *a, const char *b ) {
			return compare( a, b ) < 0;
		} );

	for ( size_t i = 0; i < num; i++ ) {
		memcpy( elements + i * size, order[i], size );
	}
}
}
