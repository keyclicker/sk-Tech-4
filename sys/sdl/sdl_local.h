/*
===============================================================================

	SDL3 platform layer: window, input and audio device.

	It runs on the desktop and in a browser. OpenGL is in sdl_gl.cpp alone, so
	that a build without it leaves that file out.

===============================================================================
*/

#ifndef __SDL_LOCAL_H__
#define __SDL_LOCAL_H__

#include <SDL3/SDL.h>

// NULL until SDLWindow_Create
extern SDL_Window *	sdlWindow;

// Open the window that parms ask for. extraFlags name the graphics API.
bool				SDLWindow_Create( const glimpParms_t &parms, SDL_WindowFlags extraFlags );

// Change size and fullscreen state, the window stays
void				SDLWindow_SetParms( const glimpParms_t &parms );

void				SDLWindow_Destroy( void );

// Tell the renderer how many pixels there are to draw
void				SDLWindow_UpdateSize( void );

#endif /* !__SDL_LOCAL_H__ */
