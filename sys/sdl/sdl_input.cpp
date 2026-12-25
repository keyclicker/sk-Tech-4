#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"
#include "../sys_local.h"
#include "sdl_local.h"

/*
==============================================================================

    Keyboard, mouse, text and clipboard.

    id's key numbers are lowercase ASCII for the keys that type it, in the
    user's layout, and K_* for the rest. The text system is Latin-1.

==============================================================================
*/

idCVar in_nograb( "in_nograb", "0", CVAR_SYSTEM | CVAR_NOCHEAT | CVAR_BOOL,
	"don't capture the mouse, for debugging" );

// what the engine asked for, which in_nograb overrides
static bool mouseWanted = false;

// SDL moves the mouse in fractions, the engine wants whole steps
static float mouseRemainder[2];

// the console key opens the console, what it types stays out of there
static bool skipText = false;

/*
================
KeyFromSDL

0 for a key the engine has no number for
================
*/
static int KeyFromSDL( const SDL_KeyboardEvent &event ) {
	// the key left of 1, whatever the layout prints on it
	if ( event.scancode == SDL_SCANCODE_GRAVE ) {
		return Sys_GetConsoleKey( false );
	}

	switch ( event.key ) {
		case SDLK_BACKSPACE: return K_BACKSPACE;
		case SDLK_DELETE: return K_DEL;
		case SDLK_INSERT: return K_INS;
		case SDLK_HOME: return K_HOME;
		case SDLK_END: return K_END;
		case SDLK_PAGEUP: return K_PGUP;
		case SDLK_PAGEDOWN: return K_PGDN;

		case SDLK_UP: return K_UPARROW;
		case SDLK_DOWN: return K_DOWNARROW;
		case SDLK_LEFT: return K_LEFTARROW;
		case SDLK_RIGHT: return K_RIGHTARROW;

		case SDLK_LALT: return K_ALT;
		case SDLK_RALT: return K_RIGHT_ALT;
		case SDLK_MODE: return K_RIGHT_ALT;
		case SDLK_LCTRL: return K_CTRL;
		case SDLK_RCTRL: return K_CTRL;
		case SDLK_LSHIFT: return K_SHIFT;
		case SDLK_RSHIFT: return K_SHIFT;
		case SDLK_LGUI: return K_LWIN;
		case SDLK_RGUI: return K_RWIN;
		case SDLK_APPLICATION: return K_MENU;
		case SDLK_MENU: return K_MENU;

		case SDLK_CAPSLOCK: return K_CAPSLOCK;
		case SDLK_SCROLLLOCK: return K_SCROLL;
		case SDLK_POWER: return K_POWER;
		case SDLK_PAUSE: return K_PAUSE;
		case SDLK_PRINTSCREEN: return K_PRINT_SCR;

		case SDLK_F1: return K_F1;
		case SDLK_F2: return K_F2;
		case SDLK_F3: return K_F3;
		case SDLK_F4: return K_F4;
		case SDLK_F5: return K_F5;
		case SDLK_F6: return K_F6;
		case SDLK_F7: return K_F7;
		case SDLK_F8: return K_F8;
		case SDLK_F9: return K_F9;
		case SDLK_F10: return K_F10;
		case SDLK_F11: return K_F11;
		case SDLK_F12: return K_F12;
		case SDLK_F13: return K_F13;
		case SDLK_F14: return K_F14;
		case SDLK_F15: return K_F15;

		case SDLK_KP_7: return K_KP_HOME;
		case SDLK_KP_8: return K_KP_UPARROW;
		case SDLK_KP_9: return K_KP_PGUP;
		case SDLK_KP_4: return K_KP_LEFTARROW;
		case SDLK_KP_5: return K_KP_5;
		case SDLK_KP_6: return K_KP_RIGHTARROW;
		case SDLK_KP_1: return K_KP_END;
		case SDLK_KP_2: return K_KP_DOWNARROW;
		case SDLK_KP_3: return K_KP_PGDN;
		case SDLK_KP_0: return K_KP_INS;
		case SDLK_KP_PERIOD: return K_KP_DEL;
		case SDLK_KP_ENTER: return K_KP_ENTER;
		case SDLK_KP_DIVIDE: return K_KP_SLASH;
		case SDLK_KP_MULTIPLY: return K_KP_STAR;
		case SDLK_KP_MINUS: return K_KP_MINUS;
		case SDLK_KP_PLUS: return K_KP_PLUS;
		case SDLK_KP_EQUALS: return K_KP_EQUALS;
		case SDLK_NUMLOCKCLEAR: return K_KP_NUMLOCK;

		// keys of western european layouts, numbered as their Latin-1 character
		case K_INVERTED_EXCLAMATION:
		case K_SUPERSCRIPT_TWO:
		case K_ACUTE_ACCENT:
		case K_MASCULINE_ORDINATOR:
		case K_GRAVE_A:
		case K_CEDILLA_C:
		case K_GRAVE_E:
		case K_GRAVE_I:
		case K_TILDE_N:
		case K_GRAVE_O:
		case K_GRAVE_U: return event.key;
	}

	return event.key < 127 ? event.key : 0;
}

/*
================
KeyEvent
================
*/
static void KeyEvent( const SDL_KeyboardEvent &event ) {
	// alt-enter toggles fullscreen
	if ( event.key == SDLK_RETURN && ( event.mod & SDL_KMOD_ALT ) ) {
		if ( event.down && !event.repeat ) {
			r_fullscreen.SetBool( !glConfig.isFullscreen );
			cmdSystem->BufferCommandText(
				CMD_EXEC_APPEND, "vid_restart partial\n" );
		}
		return;
	}

	const int key = KeyFromSDL( event );
	if ( !key ) {
		return;
	}

	Sys_QueEvent( SE_KEY, key, event.down, 0, nullptr );
	Sys_AddKeyboardPoll( key, event.down );

	if ( !event.down ) {
		return;
	}
	skipText = ( key == Sys_GetConsoleKey( false ) );

	// SDL has no text for control characters, the edit fields know ctrl-a,
	// ctrl-v and so on by them
	if ( key == K_BACKSPACE ) {
		Sys_QueEvent( SE_CHAR, '\b', 0, 0, nullptr );
	} else if ( key < ' ' ) {
		Sys_QueEvent( SE_CHAR, key, 0, 0, nullptr );
	} else if ( ( event.mod & SDL_KMOD_CTRL ) && key >= 'a' && key <= 'z' ) {
		Sys_QueEvent( SE_CHAR, key - 'a' + 1, 0, 0, nullptr );
	}
}

/*
================
TextEvent
================
*/
static void TextEvent( const char *text ) {
	if ( skipText ) {
		return;
	}
	while ( const Uint32 ch = SDL_StepUTF8( &text, nullptr ) ) {
		if ( ch >= ' ' && ch <= 0xff ) {
			Sys_QueEvent( SE_CHAR, ch, 0, 0, nullptr );
		}
	}
}

/*
================
MouseMotionEvent
================
*/
static void MouseMotionEvent( const SDL_MouseMotionEvent &event ) {
	if ( !SDL_GetWindowRelativeMouseMode( sdlWindow )
		&& !in_nograb.GetBool() ) {
		return;
	}

	mouseRemainder[0] += event.xrel;
	mouseRemainder[1] += event.yrel;

	const int dx = (int)mouseRemainder[0];
	const int dy = (int)mouseRemainder[1];

	mouseRemainder[0] -= dx;
	mouseRemainder[1] -= dy;

	if ( dx || dy ) {
		Sys_QueEvent( SE_MOUSE, dx, dy, 0, nullptr );
		Sys_AddMousePoll( M_DELTAX, dx );
		Sys_AddMousePoll( M_DELTAY, dy );
	}
}

/*
================
MouseButtonEvent
================
*/
static void MouseButtonEvent( const SDL_MouseButtonEvent &event ) {
	int button;

	switch ( event.button ) {
		case SDL_BUTTON_LEFT: button = 0; break;
		case SDL_BUTTON_RIGHT: button = 1; break;
		case SDL_BUTTON_MIDDLE: button = 2; break;
		default: button = event.button - 1; break;
	}
	if ( button > K_MOUSE8 - K_MOUSE1 ) {
		return;
	}

	Sys_QueEvent( SE_KEY, K_MOUSE1 + button, event.down, 0, nullptr );
	Sys_AddMousePoll( M_ACTION1 + button, event.down );
}

/*
================
MouseWheelEvent
================
*/
static void MouseWheelEvent( const SDL_MouseWheelEvent &event ) {
	const int key = event.integer_y < 0 ? K_MWHEELDOWN : K_MWHEELUP;

	for ( int i = 0; i < abs( event.integer_y ); i++ ) {
		Sys_QueEvent( SE_KEY, key, true, 0, nullptr );
		Sys_QueEvent( SE_KEY, key, false, 0, nullptr );
	}
	if ( event.integer_y ) {
		Sys_AddMousePoll( M_DELTAZ, event.integer_y );
	}
}

/*
================
UpdateMouseGrab
================
*/
static void UpdateMouseGrab() {
	const bool grab = mouseWanted && !in_nograb.GetBool();

	if ( sdlWindow && SDL_GetWindowRelativeMouseMode( sdlWindow ) != grab ) {
		SDL_SetWindowRelativeMouseMode( sdlWindow, grab );
		mouseRemainder[0] = mouseRemainder[1] = 0.0f;
	}
}

/*
================
Sys_PumpInput
================
*/
void Sys_PumpInput() {
	SDL_Event event;

	// com_asyncInput polls from the async thread, SDL has to stay on this one
	if ( !sdlWindow || !SDL_IsMainThread() ) {
		return;
	}

	UpdateMouseGrab();

	while ( SDL_PollEvent( &event ) ) {
		switch ( event.type ) {
			case SDL_EVENT_KEY_DOWN:
			case SDL_EVENT_KEY_UP: KeyEvent( event.key ); break;
			case SDL_EVENT_TEXT_INPUT: TextEvent( event.text.text ); break;

			case SDL_EVENT_MOUSE_MOTION:
				MouseMotionEvent( event.motion );
				break;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			case SDL_EVENT_MOUSE_BUTTON_UP:
				MouseButtonEvent( event.button );
				break;
			case SDL_EVENT_MOUSE_WHEEL: MouseWheelEvent( event.wheel ); break;

			case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
			case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
				SDLWindow_UpdateSize();
				break;

			case SDL_EVENT_QUIT:
				cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
				break;
		}
	}
}

/*
================
Sys_GrabMouseCursor

asked for every frame
================
*/
void Sys_GrabMouseCursor( bool grabIt ) {
	mouseWanted = grabIt;

	// The engine lets go for the length of a map load. A browser acts when that
	// is over, and then wants a click to give the mouse again, so there only
	// what the frame ended with counts.
	if ( SYS_CAN_WAIT ) {
		UpdateMouseGrab();
	}
}

/*
================
Sys_GetMousePosition
================
*/
bool Sys_GetMousePosition( float &x, float &y ) {
	int width, height;

	if ( !sdlWindow || SDL_GetMouseFocus() != sdlWindow
		|| SDL_GetWindowRelativeMouseMode( sdlWindow )
		|| !SDL_GetWindowSize( sdlWindow, &width, &height ) ) {
		return false;
	}

	SDL_GetMouseState( &x, &y );
	x /= Max( width, 1 );
	y /= Max( height, 1 );
	return true;
}

/*
================
Sys_InitInput
================
*/
void Sys_InitInput() {
	// off by default, without it there are no text events
	SDL_StartTextInput( sdlWindow );
	Sys_GrabMouseCursor( mouseWanted );
}

/*
================
Sys_ShutdownInput
================
*/
void Sys_ShutdownInput() {}

/*
================
Sys_MapCharForKey

key numbers follow the layout already
================
*/
unsigned char Sys_MapCharForKey( int key ) {
	return (unsigned char)key;
}

/*
================
Sys_GetClipboardData

free it with Mem_Free
================
*/
char *Sys_GetClipboardData() {
	if ( !SDL_HasClipboardText() ) {
		return nullptr;
	}

	char *utf8 = SDL_GetClipboardText();
	char *latin = static_cast<char *>( Mem_Alloc( strlen( utf8 ) + 1 ) );
	int   length = 0;

	const char *text = utf8;
	while ( const Uint32 ch = SDL_StepUTF8( &text, nullptr ) ) {
		latin[length++] = ch <= 0xff ? ch : '?';
	}
	latin[length] = '\0';

	SDL_free( utf8 );
	return latin;
}

/*
================
Sys_SetClipboardData
================
*/
void Sys_SetClipboardData( const char *string ) {
	idStr utf8;

	for ( const char *s = string; *s; s++ ) {
		char bytes[5] = {};
		SDL_UCS4ToUTF8( (unsigned char)*s, bytes );
		utf8 += bytes;
	}
	SDL_SetClipboardText( utf8.c_str() );
}
