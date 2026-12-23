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

#include "precompiled.h"

/*
==============================================================================

    idLib

==============================================================================
*/

idSys        *idLib::sys = nullptr;
idCommon     *idLib::common = nullptr;
idCVarSystem *idLib::cvarSystem = nullptr;
idFileSystem *idLib::fileSystem = nullptr;
int           idLib::frameNumber = 0;

/*
==============================================================================

    Plain data: T() is all zeros, T alone sets nothing, memcpy copies it.
    A constructor that is defaulted outside its class would break the first
    without a word, also for every struct that has such a member.

==============================================================================
*/

template<class... types>
constexpr bool isPlainData =
	( ( std::is_trivially_default_constructible_v<types>
		  && std::is_trivially_copyable_v<types> )
		&& ... );

static_assert( isPlainData<idVec2, idVec3, idVec4, idVec5, idVec6, idPolar3> );
static_assert( isPlainData<idMat2, idMat3, idMat4, idMat5, idMat6> );
static_assert( isPlainData<idAngles, idQuat, idCQuat, idRotation> );
static_assert( isPlainData<idComplex, idPlane, idPluecker> );
static_assert( isPlainData<idBounds, idSphere, idBox> );
static_assert( isPlainData<idDrawVert, idJointQuat, idJointMat> );

// starts out empty instead of undefined
static_assert( std::is_trivially_copyable_v<idFrustum> );

/*
================
idLib::Init
================
*/
void idLib::Init() {
	static_assert( sizeof( bool ) == 1 );

	// assumptions from the scripting compiler/interpreter
	static_assert( sizeof( float ) == sizeof( int ) );
	static_assert( sizeof( idVec3 ) == sizeof( float ) * 3 );

	// initialize math
	idMath::Init();

	// initialize the dictionary string pools
	idDict::Init();
}

/*
================
idLib::ShutDown
================
*/
void idLib::ShutDown() {
	// shut down the dictionary string pools
	idDict::Shutdown();
}

/*
==============================================================================

    Colors

==============================================================================
*/

idVec4 colorBlack = idVec4( 0.00f, 0.00f, 0.00f, 1.00f );
idVec4 colorWhite = idVec4( 1.00f, 1.00f, 1.00f, 1.00f );
idVec4 colorRed = idVec4( 1.00f, 0.00f, 0.00f, 1.00f );
idVec4 colorGreen = idVec4( 0.00f, 1.00f, 0.00f, 1.00f );
idVec4 colorBlue = idVec4( 0.00f, 0.00f, 1.00f, 1.00f );
idVec4 colorYellow = idVec4( 1.00f, 1.00f, 0.00f, 1.00f );
idVec4 colorMagenta = idVec4( 1.00f, 0.00f, 1.00f, 1.00f );
idVec4 colorCyan = idVec4( 0.00f, 1.00f, 1.00f, 1.00f );
idVec4 colorOrange = idVec4( 1.00f, 0.50f, 0.00f, 1.00f );
idVec4 colorPurple = idVec4( 0.60f, 0.00f, 0.60f, 1.00f );
idVec4 colorPink = idVec4( 0.73f, 0.40f, 0.48f, 1.00f );
idVec4 colorBrown = idVec4( 0.40f, 0.35f, 0.08f, 1.00f );
idVec4 colorLtGrey = idVec4( 0.75f, 0.75f, 0.75f, 1.00f );
idVec4 colorMdGrey = idVec4( 0.50f, 0.50f, 0.50f, 1.00f );
idVec4 colorDkGrey = idVec4( 0.25f, 0.25f, 0.25f, 1.00f );

/*
================
ColorFloatToByte
================
*/
ID_INLINE static byte ColorFloatToByte( float c ) {
	return FLOATSIGNBITSET( c ) ? 0 : (byte)(dword)( c * 255.0f );
}

/*
================
PackColor
================
*/
dword PackColor( const idVec4 &color ) {
	dword dw, dx, dy, dz;

	dx = ColorFloatToByte( color.x );
	dy = ColorFloatToByte( color.y );
	dz = ColorFloatToByte( color.z );
	dw = ColorFloatToByte( color.w );

	return ( dx << 0 ) | ( dy << 8 ) | ( dz << 16 ) | ( dw << 24 );
}

/*
================
UnpackColor
================
*/
void UnpackColor( const dword color, idVec4 &unpackedColor ) {
	unpackedColor.Set( ( ( color >> 0 ) & 255 ) * ( 1.0f / 255.0f ),
		( ( color >> 8 ) & 255 ) * ( 1.0f / 255.0f ),
		( ( color >> 16 ) & 255 ) * ( 1.0f / 255.0f ),
		( ( color >> 24 ) & 255 ) * ( 1.0f / 255.0f ) );
}

/*
================
PackColor
================
*/
dword PackColor( const idVec3 &color ) {
	dword dx, dy, dz;

	dx = ColorFloatToByte( color.x );
	dy = ColorFloatToByte( color.y );
	dz = ColorFloatToByte( color.z );

	return ( dx << 0 ) | ( dy << 8 ) | ( dz << 16 );
}

/*
================
UnpackColor
================
*/
void UnpackColor( const dword color, idVec3 &unpackedColor ) {
	unpackedColor.Set( ( ( color >> 0 ) & 255 ) * ( 1.0f / 255.0f ),
		( ( color >> 8 ) & 255 ) * ( 1.0f / 255.0f ),
		( ( color >> 16 ) & 255 ) * ( 1.0f / 255.0f ) );
}

/*
===============
idLib::Error
===============
*/
void idLib::Error( const char *fmt, ... ) {
	va_list argptr;
	char    text[MAX_STRING_CHARS];

	va_start( argptr, fmt );
	idStr::vsnPrintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );

	common->Error( "%s", text );
}

/*
===============
idLib::Warning
===============
*/
void idLib::Warning( const char *fmt, ... ) {
	va_list argptr;
	char    text[MAX_STRING_CHARS];

	va_start( argptr, fmt );
	idStr::vsnPrintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );

	common->Warning( "%s", text );
}

/*
==============================================================================

    Byte order functions

==============================================================================
*/

/*
================
BigRevBytes

Reverses the byte order of elcount elements in place
================
*/
void BigRevBytes( void *bp, int elsize, int elcount ) {
	byte *bytes = (byte *)bp;

	for ( int i = 0; i < elcount; i++, bytes += elsize ) {
		std::reverse( bytes, bytes + elsize );
	}
}

/*
==============================================================================

    Assertion

==============================================================================
*/

void AssertFailed( const char *file, int line, const char *expression ) {
	idLib::sys->DebugPrintf(
		"\n\nASSERTION FAILED!\n%s(%d): '%s'\n", file, line, expression );
	__builtin_trap();
}
