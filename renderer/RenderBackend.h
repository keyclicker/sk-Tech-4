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

#ifndef __RENDERBACKEND_H__
#define __RENDERBACKEND_H__

/*
===============================================================================

	Render backend.

	The front end describes a frame as a list of commands and leaves all the
	drawing to a backend, one for each graphics API. No type of any API
	appears here. See docs/rendering.md.

===============================================================================
*/

struct emptyCommand_t;

struct glimpParms_t {
	int			width;
	int			height;
	bool		fullScreen;
	bool		stereo;
	int			displayHz;
	int			multiSamples;
};

// An image in GPU memory. Each backend derives its own.
class idBackendImage {
public:
	virtual			~idBackendImage() = default;
};

struct imageLevel_t {
	const byte *	data;
	int				bytes;
};

struct imageDesc_t {
	const char *	name;				// for messages
	textureType_t	type;				// TT_2D, TT_3D or TT_CUBIC
	imageFormat_t	format;
	bool			precompressed;		// the levels have this format, else RGBA8
	int				width, height, depth;
	int				numLevels;			// of each side
	textureFilter_t	filter;
	textureRepeat_t	repeat;
};

// Vertexes or indexes in GPU memory. Each backend derives its own.
class idBackendBuffer {
public:
	virtual			~idBackendBuffer() = default;
};

enum class programType_t {
	VERTEX,
	FRAGMENT
};

// The origin is the lower left corner, as in GL.
struct pixelRect_t {
	int				x, y;
	int				width, height;
};

// RGBA8 without padding, the bottom row first. Gone after the call.
using readPixelsCallback_t = std::function<void( const byte *rgba )>;

class idRenderBackend {
public:
	virtual			~idRenderBackend() = default;

	// Open the window and get the device ready. Fills glConfig, returns
	// false if the parms don't work and others may.
	virtual bool	Init( const glimpParms_t &parms ) = 0;

	// Close the window. Harmless without a successful Init.
	virtual void	Shutdown() = 0;

	// Change the video mode and keep the device with all its objects.
	virtual bool	SetScreenParms( const glimpParms_t &parms ) = 0;

	// Run a list of RC_* commands, in order. Presents on RC_SWAP_BUFFERS.
	virtual void	ExecuteCommands( const emptyCommand_t *commands ) = 0;

	// Wait until everything is drawn, report errors.
	virtual void	Finish() = 0;

	// What gfxInfo says about this API only.
	virtual void	PrintInfo() const = 0;

	// The levels are ordered side, then mip.
	virtual idBackendImage *	AllocImage( const imageDesc_t &desc,
						const imageLevel_t *levels ) = 0;

	// The current frame may still use the image.
	virtual void	FreeImage( idBackendImage *image ) = 0;

	// What TF_DEFAULT means is in idImageManager.
	virtual void	SetImageSampling( idBackendImage *image,
						textureFilter_t filter, textureRepeat_t repeat ) = 0;

	// Replace the image with RGBA8 of any size, without mip levels.
	// Six squares below each other make a cube map.
	virtual void	UploadScratch( idImage *image, const byte *rgba,
						int width, int height ) = 0;

	// Read a level of a 2D image, RGBA8 if its format isn't compressed.
	// Returns false if the API has no way to.
	virtual bool	ReadImage( idBackendImage *image, int level,
						byte *data ) = 0;

	// Without data the contents are undefined and come with UpdateBuffer,
	// a piece at a time.
	virtual idBackendBuffer *	AllocBuffer( const void *data, int bytes,
						bool indexBuffer ) = 0;
	virtual void	UpdateBuffer( idBackendBuffer *buffer, int offset,
						const void *data, int bytes ) = 0;

	// The current frame may still use the buffer.
	virtual void	FreeBuffer( idBackendBuffer *buffer ) = 0;

	// Compile an ARB program, from "!!ARB" to "END", into a slot of the
	// shared table. Prints what is wrong with it and returns false.
	virtual bool	LoadProgram( programType_t type, int program,
						const char *text ) = 0;

	// Read what was drawn last and is not presented yet. May call back
	// later, with the pixels as they are now.
	virtual void	ReadPixels( const pixelRect_t &rect,
						readPixelsCallback_t callback ) = 0;
};

// the one r_backend names, NULL before idRenderSystem::Init
extern idRenderBackend *	backend;

// implemented by the backends
idRenderBackend *	R_GetBackendGL();		// only with SKTECH4_GL
idRenderBackend *	R_GetBackendWebGPU();	// only with SKTECH4_WEBGPU
idRenderBackend *	R_GetBackendNull();

// The window, for Init, SetScreenParms and Shutdown of every backend but
// OpenGL, which gets its own from GLimp_*. Implemented by the platform.
// Opening it fills the size and fullscreen state in glConfig.
bool				Sys_OpenWindow( const glimpParms_t &parms );
void				Sys_SetWindowParms( const glimpParms_t &parms );
void				Sys_CloseWindow( void );

#endif /* !__RENDERBACKEND_H__ */
