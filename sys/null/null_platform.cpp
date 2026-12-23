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

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "../../sound/snd_local.h"
#include "../posix/posix_public.h"

/*
===============================================================================

	Null platform.

	No window, input or sound device. The renderer believes in a complete
	OpenGL 1.4 driver whose calls do nothing, and the sound system mixes
	into a buffer nobody hears, so both run as they do in the real client.

===============================================================================
*/

/*
===============================================================================

	Input

===============================================================================
*/

void Sys_InitInput( void ) { }

void Sys_ShutdownInput( void ) { }

void Sys_GrabMouseCursor( bool grabIt ) { }

void Posix_PollInput( void ) { }

unsigned char Sys_MapCharForKey( int key ) {
	return (unsigned char)key;
}

/*
===============================================================================

	OpenGL

===============================================================================
*/

// what the ARB2 back end asks for
static const char *nullExtensions =
	"GL_ARB_multitexture "
	"GL_ARB_texture_env_combine "
	"GL_ARB_texture_cube_map "
	"GL_ARB_texture_env_dot3 "
	"GL_ARB_texture_env_add "
	"GL_ARB_texture_compression "
	"GL_EXT_texture_compression_s3tc "
	"GL_EXT_stencil_wrap "
	"GL_EXT_stencil_two_side "
	"GL_ARB_vertex_buffer_object "
	"GL_ARB_vertex_program "
	"GL_ARB_fragment_program ";

/*
================
Null_GetString
================
*/
static const GLubyte * APIENTRY Null_GetString( GLenum name ) {
	const char *string;

	switch ( name ) {
		case GL_VERSION:
			string = "1.4";
			break;
		case GL_EXTENSIONS:
			string = nullExtensions;
			break;
		default:
			string = "null";
			break;
	}
	return reinterpret_cast< const GLubyte * >( string );
}

/*
================
Null_GetIntegerv
================
*/
static void APIENTRY Null_GetIntegerv( GLenum pname, GLint *params ) {
	switch ( pname ) {
		case GL_MAX_TEXTURE_SIZE:
			*params = 4096;
			break;
		case GL_MAX_TEXTURE_UNITS_ARB:
		case GL_MAX_TEXTURE_COORDS_ARB:
		case GL_MAX_TEXTURE_IMAGE_UNITS_ARB:
			*params = MAX_MULTITEXTURE_UNITS;
			break;
		case GL_PROGRAM_ERROR_POSITION_ARB:
			*params = -1;		// the program compiled
			break;
		default:
			*params = 0;
			break;
	}
}

/*
================
Null_GenObjects

textures, buffers and programs
================
*/
static void APIENTRY Null_GenObjects( GLsizei n, GLuint *objects ) {
	static GLuint lastObject = 0;

	for ( GLsizei i = 0; i < n; i++ ) {
		objects[i] = ++lastObject;
	}
}

/*
================
GLimp_ExtensionPointer
================
*/
GLExtension_t GLimp_ExtensionPointer( const char *name ) {
	static const struct {
		const char *	name;
		GLExtension_t	proc;
	} answers[] = {
		{ "glGetString",		reinterpret_cast< GLExtension_t >( Null_GetString ) },
		{ "glGetIntegerv",		reinterpret_cast< GLExtension_t >( Null_GetIntegerv ) },
		{ "glGenTextures",		reinterpret_cast< GLExtension_t >( Null_GenObjects ) },
		{ "glGenBuffersARB",	reinterpret_cast< GLExtension_t >( Null_GenObjects ) },
		{ "glGenProgramsARB",	reinterpret_cast< GLExtension_t >( Null_GenObjects ) },
	};

	for ( const auto &answer : answers ) {
		if ( !idStr::Cmp( name, answer.name ) ) {
			return answer.proc;
		}
	}
	return QGL_NullProc( name );
}

bool GLimp_Init( glimpParms_t parms ) {
	glConfig.isFullscreen = parms.fullScreen;
	glConfig.colorBits = 32;
	glConfig.depthBits = 24;
	glConfig.stencilBits = 8;
	return true;
}

bool GLimp_SetScreenParms( glimpParms_t parms ) {
	return true;
}

void GLimp_Shutdown( void ) { }

void GLimp_SwapBuffers( void ) { }

void GLimp_SetGamma( unsigned short red[256], unsigned short green[256], unsigned short blue[256] ) { }

void GLimp_ActivateContext( void ) { }

void GLimp_DeactivateContext( void ) { }

void GLimp_EnableLogging( bool enable ) { }

/*
================
Sys_GetVideoRam

returns in megabytes
================
*/
int Sys_GetVideoRam( void ) {
	return 512;
}

/*
===============================================================================

	Sound

===============================================================================
*/

class idAudioHardwareNull : public idAudioHardware {
public:
	virtual bool			Initialize( void ) { return true; }

	virtual bool			Lock( void **buffer, ulong *size ) { return false; }
	virtual bool			Unlock( void *buffer, dword size ) { return false; }
	virtual bool			GetCurrentPosition( ulong *position ) { return false; }

	virtual bool			Flush( void ) { return true; }
	virtual void			Write( bool flushing ) { }

	virtual int				GetNumberOfSpeakers( void ) { return NUM_SPEAKERS; }
	virtual int				GetMixBufferSize( void ) { return sizeof( mixBuffer ); }
	virtual short *			GetMixBuffer( void ) { return mixBuffer; }

private:
	static const int		NUM_SPEAKERS = 2;

	short					mixBuffer[MIXBUFFER_SAMPLES * NUM_SPEAKERS];
};

/*
================
idAudioHardware::Alloc
================
*/
idAudioHardware *idAudioHardware::Alloc( void ) {
	return new idAudioHardwareNull;
}
