#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "sdl_local.h"

/*
===============================================================================

	OpenGL context.

	The renderer needs the compatibility profile: ARB programs, the matrix
	stack and immediate mode.

===============================================================================
*/

static SDL_GLContext	glContext = NULL;

/*
================
GLimp_ExtensionPointer
================
*/
GLExtension_t GLimp_ExtensionPointer( const char *name ) {
	return reinterpret_cast< GLExtension_t >( SDL_GL_GetProcAddress( name ) );
}

/*
================
GLimp_Init
================
*/
bool GLimp_Init( glimpParms_t parms ) {
	common->Printf( "Initializing the OpenGL window\n" );

	// these stay set until the video subsystem quits
	if ( !SDL_InitSubSystem( SDL_INIT_VIDEO ) ) {
		common->Printf( "...SDL has no video: %s\n", SDL_GetError() );
		return false;
	}

	const struct {
		SDL_GLAttr	attr;
		int			value;
	} attributes[] = {
		{ SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY },
		{ SDL_GL_RED_SIZE, 8 },
		{ SDL_GL_GREEN_SIZE, 8 },
		{ SDL_GL_BLUE_SIZE, 8 },
		{ SDL_GL_ALPHA_SIZE, 8 },		// materials blend with destination alpha
		{ SDL_GL_DEPTH_SIZE, 24 },
		{ SDL_GL_STENCIL_SIZE, 8 },
		{ SDL_GL_DOUBLEBUFFER, 1 },
		{ SDL_GL_MULTISAMPLEBUFFERS, parms.multiSamples > 1 ? 1 : 0 },
		{ SDL_GL_MULTISAMPLESAMPLES, parms.multiSamples > 1 ? parms.multiSamples : 0 },
	};
	for ( const auto &attribute : attributes ) {
		SDL_GL_SetAttribute( attribute.attr, attribute.value );
	}

	// the window holds the subsystem from here on
	const bool created = SDLWindow_Create( parms, SDL_WINDOW_OPENGL );
	SDL_QuitSubSystem( SDL_INIT_VIDEO );
	if ( !created ) {
		return false;
	}

	glContext = SDL_GL_CreateContext( sdlWindow );
	if ( !glContext ) {
		common->Printf( "...can't create an OpenGL context: %s\n", SDL_GetError() );
		SDLWindow_Destroy();
		return false;
	}

	int alphaBits;
	SDL_GL_GetAttribute( SDL_GL_BUFFER_SIZE, &glConfig.colorBits );
	SDL_GL_GetAttribute( SDL_GL_ALPHA_SIZE, &alphaBits );
	SDL_GL_GetAttribute( SDL_GL_DEPTH_SIZE, &glConfig.depthBits );
	SDL_GL_GetAttribute( SDL_GL_STENCIL_SIZE, &glConfig.stencilBits );
	common->Printf( "...%d color bits, %d alpha, %d depth, %d stencil\n",
		glConfig.colorBits, alphaBits, glConfig.depthBits, glConfig.stencilBits );

	r_swapInterval.SetModified();
	return true;
}

/*
================
GLimp_SetScreenParms
================
*/
bool GLimp_SetScreenParms( glimpParms_t parms ) {
	SDLWindow_SetParms( parms );
	return true;
}

/*
================
GLimp_Shutdown
================
*/
void GLimp_Shutdown( void ) {
	if ( glContext ) {
		SDL_GL_DestroyContext( glContext );
		glContext = NULL;
	}
	SDLWindow_Destroy();
}

/*
================
GLimp_SwapBuffers
================
*/
void GLimp_SwapBuffers( void ) {
	if ( r_swapInterval.IsModified() ) {
		r_swapInterval.ClearModified();
		SDL_GL_SetSwapInterval( r_swapInterval.GetInteger() );
	}
	SDL_GL_SwapWindow( sdlWindow );
}

/*
================
GLimp_ActivateContext
================
*/
void GLimp_ActivateContext( void ) {
	SDL_GL_MakeCurrent( sdlWindow, glContext );
}

/*
================
GLimp_DeactivateContext
================
*/
void GLimp_DeactivateContext( void ) {
	SDL_GL_MakeCurrent( sdlWindow, NULL );
}

/*
================
GLimp_EnableLogging
================
*/
void GLimp_EnableLogging( bool enable ) { }
