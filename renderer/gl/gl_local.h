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

#include "qgl.h"
#include "../tr_local.h"

#define GL_INDEX_TYPE		GL_UNSIGNED_INT		// glIndex_t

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

/*
====================================================================

IMPLEMENTATION SPECIFIC FUNCTIONS

The window and context for this backend, each platform has its own.

====================================================================
*/

bool		GLimp_Init( glimpParms_t parms );
// Opens the window and sets glConfig.vidWidth and vidHeight to its size in
// pixels, which may differ from the parms. 0 x 0 leaves it to the platform.
// If the desired mode can't be set satisfactorily, false will be returned.
// The renderer will then reset the glimpParms to "safe mode" of 640x480
// fullscreen and try again.  If that also fails, the error will be fatal.

bool		GLimp_SetScreenParms( glimpParms_t parms );
// will set up gl up with the new parms

void		GLimp_Shutdown( void );
// Destroys the rendering context, closes the window and resets the resolution.

void		GLimp_SwapBuffers( void );
// Calls the system specific swapbuffers routine, and may also perform
// other system specific cvar checks that happen every frame.
// This will not be called if 'r_drawBuffer GL_FRONT'

void		GLimp_ActivateContext( void );
void		GLimp_DeactivateContext( void );
// These are used for managing SMP handoffs of the OpenGL context
// between threads, and as a performance tunining aid.  Setting
// 'r_skipRenderContext 1' will call GLimp_DeactivateContext() before
// the 3D rendering code, and GLimp_ActivateContext() afterwards.  On
// most OpenGL implementations, this will result in all OpenGL calls
// being immediate returns, which lets us guage how much time is
// being spent inside OpenGL.

/*
====================================================================

GL wrapper/helper functions

====================================================================
*/

void	GL_SelectTexture( int unit );
void	GL_CheckErrors( void );
void	GL_ClearStateDelta( void );
void	GL_State( int stateVector );
void	GL_TexEnv( int env );
void	GL_Cull( int cullType );

/*
============================================================

RENDER

============================================================
*/

void RB_EnterWeaponDepthHack();
void RB_EnterModelDepthHack( float depth );
void RB_LeaveDepthHack();
void RB_DrawElementsImmediate( const srfTriangles_t *tri );
void RB_RenderTriangleSurface( const srfTriangles_t *tri );
void RB_T_RenderTriangleSurface( const drawSurf_t *surf );
void RB_RenderDrawSurfListWithFunction( drawSurf_t **drawSurfs, int numDrawSurfs, 
					  void (*triFunc_)( const drawSurf_t *) );
void RB_RenderDrawSurfChainWithFunction( const drawSurf_t *drawSurfs, 
										void (*triFunc_)( const drawSurf_t *) );
void RB_DrawShaderPasses( drawSurf_t **drawSurfs, int numDrawSurfs );
void RB_LoadShaderTextureMatrix( const float *shaderRegisters, const textureStage_t *texture );

void RB_DrawView( const void *data );

void RB_STD_LightScale( void );
void RB_BeginDrawingView (void);

/*
============================================================

DRAW_STANDARD

============================================================
*/

void RB_DrawElementsWithCounters( const srfTriangles_t *tri );
void RB_DrawShadowElementsWithCounters( const srfTriangles_t *tri, int numIndexes );
void RB_STD_FillDepthBuffer( drawSurf_t **drawSurfs, int numDrawSurfs );
void RB_BindVariableStageImage( const textureStage_t *texture, const float *shaderRegisters );
void RB_BindStageTexture( const float *shaderRegisters, const textureStage_t *texture, const drawSurf_t *surf );
void RB_FinishStageTexture( const textureStage_t *texture, const drawSurf_t *surf );
void RB_StencilShadowPass( const drawSurf_t *drawSurfs );
void RB_STD_DrawView( void );
void RB_STD_FogAllLights( void );

/*
============================================================

DRAW_*

============================================================
*/

void	R_InitGammaCorrection( void );
void	RB_ARB2_CorrectGamma( void );
void	RB_ARB2_DrawInteractions( void );

/*
============================================================

TR_RENDERTOOLS

============================================================
*/

void RB_DrawBounds( const idBounds &bounds );
void RB_PolygonClear( void );
void RB_ScanStencilBuffer( void );
void RB_ShowDestinationAlpha( void );
void RB_ShowOverdraw( void );
void RB_RenderDebugTools( drawSurf_t **drawSurfs, int numDrawSurfs );

/*
=============================================================

TR_BACKEND

=============================================================
*/

void RB_SetDefaultGLState( void );
void RB_SetGL2D( void );

#endif /* !__GL_LOCAL_H__ */
