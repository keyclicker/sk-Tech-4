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

#ifndef __GL_LOCAL_H__
#define __GL_LOCAL_H__

/*
===============================================================================

	What the files of the OpenGL backend share.

===============================================================================
*/

#include "../tr_local.h"

// what the driver can do, beyond what every backend puts in glConfig
struct glCaps_t {
	const char *	extensions_string;

	int				maxTextureUnits;		// fixed-function ones
	int				maxTextureCoords;
	int				maxTextureImageUnits;	// for fragment programs

	bool			anisotropicAvailable;
	bool			textureLODBiasAvailable;
	bool			texture3DAvailable;
	bool			depthBoundsTestAvailable;
};

extern glCaps_t		glCaps;

const int MAX_MULTITEXTURE_UNITS = 8;

struct tmu_t {
	GLuint			current2DMap;
	GLuint			current3DMap;
	GLuint			currentCubeMap;
	int				texEnv;
	textureType_t	textureType;			// the target that is enabled
};

// what the context is set to, to leave out redundant calls
struct glState_t {
	tmu_t			tmu[MAX_MULTITEXTURE_UNITS];
	int				currenttmu;

	int				faceCulling;
	int				glStateBits;
	bool			forceGlState;			// the next GL_State will ignore glStateBits and set everything
};

extern glState_t	glState;

class idBackendImageGL : public idBackendImage {
public:
	GLuint			texnum;
	GLenum			target;
	imageFormat_t	format;
	int				width, height;			// as allocated, for ReadImage
};

class idBackendBufferGL : public idBackendBuffer {
public:
	GLuint			vbo;
	GLenum			target;
};

class idRenderBackendGL : public idRenderBackend {
public:
	bool			Init( const glimpParms_t &parms ) override;
	void			Shutdown() override;
	bool			SetScreenParms( const glimpParms_t &parms ) override;

	void			ExecuteCommands( const emptyCommand_t *commands ) override;
	void			Finish() override;

	void			PrintInfo() const override;

	idBackendImage *	AllocImage( const imageDesc_t &desc,
						const imageLevel_t *levels ) override;
	void			FreeImage( idBackendImage *image ) override;
	void			SetImageSampling( idBackendImage *image,
						textureFilter_t filter, textureRepeat_t repeat ) override;
	void			UploadScratch( idImage *image, const byte *rgba,
						int width, int height ) override;
	bool			ReadImage( idBackendImage *image, int level,
						byte *data ) override;

	idBackendBuffer *	AllocBuffer( const void *data, int bytes,
						bool indexBuffer ) override;
	void			UpdateBuffer( idBackendBuffer *buffer, int offset,
						const void *data, int bytes ) override;
	void			FreeBuffer( idBackendBuffer *buffer ) override;

	bool			LoadProgram( programType_t type, int program,
						const char *text ) override;

	void			ReadPixels( const pixelRect_t &rect,
						readPixelsCallback_t callback ) override;

private:
	// names to use again, OpenGL waits for the frames that use them
	idList<idBackendBufferGL *>	freeBuffers;
};

// Make the image active on the current texture unit, and enable its target
// for the fixed-function pipeline. Loads it if necessary.
void				GL_BindImage( idImage *image );

// Disable the active texture unit.
void				GL_BindNull();

// Copy a part of the back buffer to a power of two image. With
// useOversizedBuffer it may be larger than needed, so views don't thrash it.
void				GL_CopyFramebuffer( idImage *image, int x, int y,
						int width, int height, bool useOversizedBuffer );

// Binds the buffer of the block. Returns the offset of the block in it, as
// the pointer that gl*Pointer and glDrawElements want.
void *				GL_BindVertexCache( const vertCache_t *block );

#endif /* !__GL_LOCAL_H__ */
