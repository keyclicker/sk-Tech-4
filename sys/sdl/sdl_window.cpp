#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../renderer/tr_local.h"
#include "sdl_local.h"

/*
==============================================================================

    The window.

    Sizes from r_mode are in pixels. SDL places windows in its own units,
    and a unit holds several pixels on a high density display.

==============================================================================
*/

SDL_Window *sdlWindow = NULL;

// what was asked for last, to tell a new r_mode from a window the user resized
static glimpParms_t lastParms;

/*
================
WindowedSize

in window units
================
*/
static SDL_Point WindowedSize(
	SDL_DisplayID display, const glimpParms_t &parms ) {
	if ( parms.width && parms.height ) {
		const SDL_DisplayMode *desktop = SDL_GetDesktopDisplayMode( display );
		const float density = desktop && desktop->pixel_density > 0.0f
			? desktop->pixel_density
			: 1.0f;

		return { (int)SDL_lroundf( parms.width / density ),
			(int)SDL_lroundf( parms.height / density ) };
	}

	// no size given: most of the desktop
	SDL_Rect usable;
	if ( !SDL_GetDisplayUsableBounds( display, &usable ) ) {
		return { SCREEN_WIDTH, SCREEN_HEIGHT };
	}
	return { usable.w * 3 / 4, usable.h * 3 / 4 };
}

/*
================
SetFullscreen

A mode of exactly the size asked for, else the desktop as it is
================
*/
static void SetFullscreen( const glimpParms_t &parms ) {
	SDL_DisplayMode mode;
	bool            found = false;

	if ( parms.width && parms.height ) {
		const SDL_DisplayID display = SDL_GetDisplayForWindow( sdlWindow );

		found = SDL_GetClosestFullscreenDisplayMode( display, parms.width,
					parms.height, parms.displayHz, true, &mode )
			&& SDL_lroundf( mode.w * mode.pixel_density ) == parms.width
			&& SDL_lroundf( mode.h * mode.pixel_density ) == parms.height;

		if ( !found ) {
			common->Printf( "...no %d x %d display mode, using the desktop's\n",
				parms.width, parms.height );
		}
	}

	SDL_SetWindowFullscreenMode( sdlWindow, found ? &mode : NULL );

	if ( !SDL_SetWindowFullscreen( sdlWindow, true ) ) {
		common->Printf( "...can't go fullscreen: %s\n", SDL_GetError() );
	}
}

/*
================
SDLWindow_Create
================
*/
bool SDLWindow_Create( const glimpParms_t &parms, SDL_WindowFlags extraFlags ) {
	if ( !SDL_InitSubSystem( SDL_INIT_VIDEO ) ) {
		common->Printf( "...SDL has no video: %s\n", SDL_GetError() );
		return false;
	}

	const SDL_Point size = WindowedSize( SDL_GetPrimaryDisplay(), parms );

	sdlWindow = SDL_CreateWindow( GAME_NAME, size.x, size.y,
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | extraFlags );
	if ( !sdlWindow ) {
		common->Printf( "...can't open a window: %s\n", SDL_GetError() );
		SDL_QuitSubSystem( SDL_INIT_VIDEO );
		return false;
	}

	if ( parms.fullScreen ) {
		SetFullscreen( parms );
	}
	SDL_SyncWindow( sdlWindow );

	lastParms = parms;
	SDLWindow_UpdateSize();

	common->Printf( "...%s video, %d x %d %s\n", SDL_GetCurrentVideoDriver(),
		glConfig.vidWidth, glConfig.vidHeight,
		glConfig.isFullscreen ? "fullscreen" : "windowed" );
	return true;
}

/*
================
SDLWindow_SetParms
================
*/
void SDLWindow_SetParms( const glimpParms_t &parms ) {
	if ( parms.fullScreen ) {
		SetFullscreen( parms );
	} else {
		// brings back the size the window had
		SDL_SetWindowFullscreen( sdlWindow, false );

		if ( parms.width != lastParms.width
			|| parms.height != lastParms.height ) {
			const SDL_Point size =
				WindowedSize( SDL_GetDisplayForWindow( sdlWindow ), parms );
			SDL_SetWindowSize( sdlWindow, size.x, size.y );
		}
	}
	SDL_SyncWindow( sdlWindow );

	lastParms = parms;
	SDLWindow_UpdateSize();
}

/*
================
SDLWindow_Destroy
================
*/
void SDLWindow_Destroy( void ) {
	if ( sdlWindow ) {
		SDL_DestroyWindow( sdlWindow );
		sdlWindow = NULL;
		SDL_QuitSubSystem( SDL_INIT_VIDEO );
	}
}

/*
================
SDLWindow_UpdateSize
================
*/
void SDLWindow_UpdateSize( void ) {
	int width, height;

	// a minimized window may have no pixels, but the renderer needs some
	if ( SDL_GetWindowSizeInPixels( sdlWindow, &width, &height ) && width > 0
		&& height > 0 ) {
		glConfig.vidWidth = width;
		glConfig.vidHeight = height;
	}

	glConfig.isFullscreen =
		( SDL_GetWindowFlags( sdlWindow ) & SDL_WINDOW_FULLSCREEN ) != 0;

	const SDL_DisplayMode *mode =
		SDL_GetCurrentDisplayMode( SDL_GetDisplayForWindow( sdlWindow ) );
	glConfig.displayFrequency = mode ? SDL_lroundf( mode->refresh_rate ) : 0;
}

/*
================
Sys_OpenWindow

for every backend but OpenGL, whose window has to know about it
================
*/
bool Sys_OpenWindow( const glimpParms_t &parms ) {
	glimpParms_t windowParms = parms;

#ifdef __EMSCRIPTEN__
	// a page can only go fullscreen after a click
	windowParms.fullScreen = false;
#endif

	return SDLWindow_Create( windowParms, 0 );
}

/*
================
Sys_SetWindowParms
================
*/
void Sys_SetWindowParms( const glimpParms_t &parms ) {
	SDLWindow_SetParms( parms );
}

/*
================
Sys_CloseWindow
================
*/
void Sys_CloseWindow( void ) {
	SDLWindow_Destroy();
}

/*
================
Sys_GetVideoRam

in megabytes. SDL can't tell, and every GPU that runs this has enough
================
*/
int Sys_GetVideoRam( void ) {
#ifdef __EMSCRIPTEN__
	// gets the high quality preset, as ultra would unpack every texture
	return 256;
#else
	return 512;
#endif
}
