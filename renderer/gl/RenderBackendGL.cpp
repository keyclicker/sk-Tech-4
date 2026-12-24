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

#include "../../idlib/precompiled.h"

#include "gl_local.h"

glCaps_t  glCaps;
glState_t glState;

/*
=================
R_GetBackendGL
=================
*/
idRenderBackend *R_GetBackendGL() {
	static idRenderBackendGL backendGL;

	return &backendGL;
}

/*
=================
R_CheckExtension
=================
*/
static bool R_CheckExtension( const char *name ) {
	if ( !strstr( glCaps.extensions_string, name ) ) {
		common->Printf( "X..%s not found\n", name );
		return false;
	}

	common->Printf( "...using %s\n", name );
	return true;
}

/*
==================
R_CheckRequiredExtensions

The ARB2 path is the only one, so a driver without these is of no use
==================
*/
static void R_CheckRequiredExtensions() {
	static const char *required[] = {
		"GL_ARB_multitexture",
		"GL_ARB_texture_env_combine",
		"GL_ARB_texture_cube_map",
		"GL_ARB_texture_env_dot3",
		"GL_ARB_vertex_buffer_object",
		"GL_ARB_vertex_program",
		"GL_ARB_fragment_program",
	};

	bool complete = true;
	for ( const char *name : required ) {
		complete &= R_CheckExtension( name );
	}

	if ( !complete ) {
		common->FatalError(
			"%s", common->GetLanguageDict()->GetString( "#str_06780" ) );
	}

	// GL_ARB_multitexture
	QGL_LoadExtension( qglMultiTexCoord2fARB, "glMultiTexCoord2fARB" );
	QGL_LoadExtension( qglMultiTexCoord2fvARB, "glMultiTexCoord2fvARB" );
	QGL_LoadExtension( qglActiveTextureARB, "glActiveTextureARB" );
	QGL_LoadExtension( qglClientActiveTextureARB, "glClientActiveTextureARB" );

	qglGetIntegerv( GL_MAX_TEXTURE_UNITS_ARB, &glCaps.maxTextureUnits );
	if ( glCaps.maxTextureUnits > MAX_MULTITEXTURE_UNITS ) {
		glCaps.maxTextureUnits = MAX_MULTITEXTURE_UNITS;
	}
	qglGetIntegerv( GL_MAX_TEXTURE_COORDS_ARB, &glCaps.maxTextureCoords );
	qglGetIntegerv(
		GL_MAX_TEXTURE_IMAGE_UNITS_ARB, &glCaps.maxTextureImageUnits );

	// GL_ARB_vertex_buffer_object
	QGL_LoadExtension( qglBindBufferARB, "glBindBufferARB" );
	QGL_LoadExtension( qglDeleteBuffersARB, "glDeleteBuffersARB" );
	QGL_LoadExtension( qglGenBuffersARB, "glGenBuffersARB" );
	QGL_LoadExtension( qglBufferDataARB, "glBufferDataARB" );
	QGL_LoadExtension( qglBufferSubDataARB, "glBufferSubDataARB" );

	// GL_ARB_vertex_program, GL_ARB_fragment_program
	QGL_LoadExtension( qglVertexAttribPointerARB, "glVertexAttribPointerARB" );
	QGL_LoadExtension(
		qglEnableVertexAttribArrayARB, "glEnableVertexAttribArrayARB" );
	QGL_LoadExtension(
		qglDisableVertexAttribArrayARB, "glDisableVertexAttribArrayARB" );
	QGL_LoadExtension( qglProgramStringARB, "glProgramStringARB" );
	QGL_LoadExtension( qglBindProgramARB, "glBindProgramARB" );
	QGL_LoadExtension( qglDeleteProgramsARB, "glDeleteProgramsARB" );
	QGL_LoadExtension( qglGenProgramsARB, "glGenProgramsARB" );
	QGL_LoadExtension(
		qglProgramEnvParameter4fvARB, "glProgramEnvParameter4fvARB" );
	QGL_LoadExtension(
		qglProgramLocalParameter4fvARB, "glProgramLocalParameter4fvARB" );
}

/*
==================
R_CheckOptionalExtensions
==================
*/
static void R_CheckOptionalExtensions() {
	const float glVersion = atof( glConfig.version_string );

	// GL_ARB_texture_compression + GL_S3_s3tc
	// DRI drivers may have GL_ARB_texture_compression but no
	// GL_EXT_texture_compression_s3tc
	glConfig.textureCompressionAvailable =
		R_CheckExtension( "GL_ARB_texture_compression" )
		&& R_CheckExtension( "GL_EXT_texture_compression_s3tc" );
	if ( glConfig.textureCompressionAvailable ) {
		QGL_LoadExtension(
			qglCompressedTexImage2DARB, "glCompressedTexImage2DARB" );
		QGL_LoadExtension(
			qglGetCompressedTexImageARB, "glGetCompressedTexImageARB" );
	}

	// GL_EXT_texture_filter_anisotropic
	glConfig.maxTextureAnisotropy = 1;
	glCaps.anisotropicAvailable =
		R_CheckExtension( "GL_EXT_texture_filter_anisotropic" );
	if ( glCaps.anisotropicAvailable ) {
		qglGetFloatv(
			GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &glConfig.maxTextureAnisotropy );
		common->Printf(
			"   maxTextureAnisotropy: %f\n", glConfig.maxTextureAnisotropy );
	}

	// GL_EXT_texture_lod_bias
	// The actual extension is broken as specificed, storing the state in the
	// texture unit instead of the texture object.  The behavior in GL 1.4 is
	// the behavior we use.
	glCaps.textureLODBiasAvailable =
		glVersion >= 1.4f || R_CheckExtension( "GL_EXT_texture_lod" );
	if ( glCaps.textureLODBiasAvailable ) {
		common->Printf( "...using %s\n", "GL_1.4_texture_lod_bias" );
	} else {
		common->Printf( "X..%s not found\n", "GL_1.4_texture_lod_bias" );
	}

	// GL_EXT_texture3D (not currently used for anything)
	glCaps.texture3DAvailable = R_CheckExtension( "GL_EXT_texture3D" );
	if ( glCaps.texture3DAvailable ) {
		QGL_LoadExtension( qglTexImage3D, "glTexImage3D" );
	}

	// GL_EXT_depth_bounds_test
	glCaps.depthBoundsTestAvailable =
		R_CheckExtension( "EXT_depth_bounds_test" );
	if ( glCaps.depthBoundsTestAvailable ) {
		QGL_LoadExtension( qglDepthBoundsEXT, "glDepthBoundsEXT" );
	}
}

/*
==================
GL_CheckErrors
==================
*/
void GL_CheckErrors() {
	int  err;
	char s[64];
	int  i;

	// check for up to 10 errors pending
	for ( i = 0; i < 10; i++ ) {
		err = qglGetError();
		if ( err == GL_NO_ERROR ) {
			return;
		}
		switch ( err ) {
			case GL_INVALID_ENUM: strcpy( s, "GL_INVALID_ENUM" ); break;
			case GL_INVALID_VALUE: strcpy( s, "GL_INVALID_VALUE" ); break;
			case GL_INVALID_OPERATION:
				strcpy( s, "GL_INVALID_OPERATION" );
				break;
			case GL_STACK_OVERFLOW: strcpy( s, "GL_STACK_OVERFLOW" ); break;
			case GL_STACK_UNDERFLOW: strcpy( s, "GL_STACK_UNDERFLOW" ); break;
			case GL_OUT_OF_MEMORY: strcpy( s, "GL_OUT_OF_MEMORY" ); break;
			default: idStr::snPrintf( s, sizeof( s ), "%i", err ); break;
		}

		if ( !r_ignoreGLErrors.GetBool() ) {
			common->Printf( "GL_CheckErrors: %s\n", s );
		}
	}
}

/*
==================
idRenderBackendGL::Init
==================
*/
bool idRenderBackendGL::Init( const glimpParms_t &parms ) {
	if ( !GLimp_Init( parms ) ) {
		return false;
	}

	if ( !QGL_Init() ) {
		Shutdown();
		return false;
	}

	// get our config strings
	glConfig.vendor_string = (const char *)qglGetString( GL_VENDOR );
	glConfig.renderer_string = (const char *)qglGetString( GL_RENDERER );
	glConfig.version_string = (const char *)qglGetString( GL_VERSION );
	glCaps.extensions_string = (const char *)qglGetString( GL_EXTENSIONS );

	// stubbed or broken drivers may report 0...
	qglGetIntegerv( GL_MAX_TEXTURE_SIZE, &glConfig.maxTextureSize );
	if ( glConfig.maxTextureSize <= 0 ) {
		glConfig.maxTextureSize = 256;
	}

	// recheck all the extensions
	R_CheckRequiredExtensions();
	R_CheckOptionalExtensions();

	R_InitGammaCorrection();

	return true;
}

/*
==================
idRenderBackendGL::Shutdown
==================
*/
void idRenderBackendGL::Shutdown() {
	// the names go with the context
	freeBuffers.DeleteContents( true );

	QGL_Shutdown();
	GLimp_Shutdown();
}

/*
==================
idRenderBackendGL::SetScreenParms
==================
*/
bool idRenderBackendGL::SetScreenParms( const glimpParms_t &parms ) {
	return GLimp_SetScreenParms( parms );
}

/*
==================
idRenderBackendGL::Finish
==================
*/
void idRenderBackendGL::Finish() {
	qglFinish();

	const GLenum error = qglGetError();
	if ( error != GL_NO_ERROR ) {
		common->Printf( "glGetError() = 0x%x\n", error );
	}
}

/*
==================
idRenderBackendGL::ReadPixels
==================
*/
void idRenderBackendGL::ReadPixels(
	const pixelRect_t &rect, readPixelsCallback_t callback ) {
	idList<byte> rgba;
	rgba.SetNum( rect.width * rect.height * 4 );

	qglReadBuffer( GL_BACK );
	qglReadPixels( rect.x, rect.y, rect.width, rect.height, GL_RGBA,
		GL_UNSIGNED_BYTE, rgba.Ptr() );

	callback( rgba.Ptr() );
}

/*
==================
idRenderBackendGL::PrintInfo
==================
*/
void idRenderBackendGL::PrintInfo() const {
	common->Printf( "GL_EXTENSIONS: %s\n", glCaps.extensions_string );
	common->Printf( "GL_MAX_TEXTURE_UNITS_ARB: %d\n", glCaps.maxTextureUnits );
	common->Printf(
		"GL_MAX_TEXTURE_COORDS_ARB: %d\n", glCaps.maxTextureCoords );
	common->Printf(
		"GL_MAX_TEXTURE_IMAGE_UNITS_ARB: %d\n", glCaps.maxTextureImageUnits );

	if ( r_finish.GetBool() ) {
		common->Printf( "Forcing glFinish\n" );
	} else {
		common->Printf( "glFinish not forced\n" );
	}
}

/*
==================
idRenderBackendGL::AllocBuffer
==================
*/
idBackendBuffer *idRenderBackendGL::AllocBuffer(
	const void *data, int bytes, bool indexBuffer ) {
	idBackendBufferGL *buffer;

	if ( freeBuffers.Num() ) {
		buffer = freeBuffers[freeBuffers.Num() - 1];
		freeBuffers.SetNum( freeBuffers.Num() - 1, false );
	} else {
		buffer = new idBackendBufferGL;
		qglGenBuffersARB( 1, &buffer->vbo );
	}

	buffer->target =
		indexBuffer ? GL_ELEMENT_ARRAY_BUFFER_ARB : GL_ARRAY_BUFFER_ARB;

	qglBindBufferARB( buffer->target, buffer->vbo );
	qglBufferDataARB( buffer->target, bytes, data,
		data ? GL_STATIC_DRAW_ARB : GL_STREAM_DRAW_ARB );

	return buffer;
}

/*
==================
idRenderBackendGL::UpdateBuffer
==================
*/
void idRenderBackendGL::UpdateBuffer(
	idBackendBuffer *buffer, int offset, const void *data, int bytes ) {
	const idBackendBufferGL *bufferGL =
		static_cast<idBackendBufferGL *>( buffer );

	qglBindBufferARB( bufferGL->target, bufferGL->vbo );
	qglBufferSubDataARB( bufferGL->target, offset, bytes, data );
}

/*
==================
idRenderBackendGL::FreeBuffer
==================
*/
void idRenderBackendGL::FreeBuffer( idBackendBuffer *buffer ) {
	freeBuffers.Append( static_cast<idBackendBufferGL *>( buffer ) );
}

/*
==================
GL_BindVertexCache
==================
*/
void *GL_BindVertexCache( const vertCache_t *block ) {
	const int                offset = vertexCache.Position( block );
	const idBackendBufferGL *buffer =
		static_cast<idBackendBufferGL *>( block->buffer );

	qglBindBufferARB( buffer->target, buffer->vbo );

	return reinterpret_cast<void *>( static_cast<intptr_t>( offset ) );
}
