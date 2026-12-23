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
	bool			sharedTexturePaletteAvailable;
	bool			depthBoundsTestAvailable;
};

extern glCaps_t		glCaps;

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

	idBackendBuffer *	AllocBuffer( const void *data, int bytes,
						bool indexBuffer ) override;
	void			UpdateBuffer( idBackendBuffer *buffer, int offset,
						const void *data, int bytes ) override;
	void			FreeBuffer( idBackendBuffer *buffer ) override;

private:
	// names to use again, OpenGL waits for the frames that use them
	idList<idBackendBufferGL *>	freeBuffers;
};

// Binds the buffer of the block. Returns the offset of the block in it, as
// the pointer that gl*Pointer and glDrawElements want.
void *				GL_BindVertexCache( const vertCache_t *block );

#endif /* !__GL_LOCAL_H__ */
