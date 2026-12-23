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

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "gl_local.h"

/*
==============================================================================

    OpenGL function pointers.

    They are never NULL: until QGL_Init, and in executables without a
    renderer, they point to functions that do nothing.

==============================================================================
*/

template<typename type>
struct nullProc_t;

template<typename type, typename... args>
struct nullProc_t<type( APIENTRY * )( args... )> {
	static type APIENTRY Call( args... ) { return type(); }
};

#define QGLPROC( name, type, args ) \
	type( APIENTRY *q##name ) args = nullProc_t<type( APIENTRY * ) args>::Call;
#include "qgl_proc.h"

/*
==================
QGL_Init
==================
*/
bool QGL_Init( void ) {
	bool complete = true;

#define QGLPROC( name, type, args )                                 \
	if ( GLExtension_t proc = GLimp_ExtensionPointer( #name ) ) {   \
		q##name = reinterpret_cast<decltype( q##name )>( proc );    \
	} else {                                                        \
		common->Warning( "OpenGL function '%s' not found", #name ); \
		complete = false;                                           \
	}
#define QGLPROC_EXT( name, type, args )
#include "qgl_proc.h"

	return complete;
}

/*
==================
QGL_Shutdown
==================
*/
void QGL_Shutdown( void ) {
#define QGLPROC( name, type, args ) \
	q##name = nullProc_t<decltype( q##name )>::Call;
#include "qgl_proc.h"
}

/*
==================
QGL_NullProc
==================
*/
GLExtension_t QGL_NullProc( const char *name ) {
#define QGLPROC( name_, type, args )                     \
	if ( !idStr::Cmp( name, #name_ ) ) {                 \
		return reinterpret_cast<GLExtension_t>(          \
			nullProc_t<type( APIENTRY * ) args>::Call ); \
	}
#include "qgl_proc.h"

	return NULL;
}
