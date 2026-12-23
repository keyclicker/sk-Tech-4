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

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/
/*
** QGL.H
*/

#ifndef __QGL_H__
#define __QGL_H__

// use our local glext.h, not the one of the system
// http://oss.sgi.com/projects/ogl-sample/ABI/
#define GL_GLEXT_LEGACY
#include <GL/gl.h>

#ifndef APIENTRY
	#define APIENTRY
#endif

#include "glext.h"

typedef void (*GLExtension_t)( void );

// implemented by the platform: finds any OpenGL function by its name
GLExtension_t	GLimp_ExtensionPointer( const char *name );

// finds the core functions, returns false if the driver lacks one.
// Needs a current context
bool			QGL_Init( void );

// points all functions back at their no-op versions
void			QGL_Shutdown( void );

// a function that does nothing and returns zero, NULL for an unknown name
GLExtension_t	QGL_NullProc( const char *name );

// finds the function of an extension, keeps the no-op version if there is none
template< typename type >
void QGL_LoadExtension( type *&proc, const char *name ) {
	if ( GLExtension_t found = GLimp_ExtensionPointer( name ) ) {
		proc = reinterpret_cast< type * >( found );
	}
}

// the qgl* function pointers
#define QGLPROC( name, type, args )	extern type ( APIENTRY *q##name ) args;
#include "qgl_proc.h"

#endif
