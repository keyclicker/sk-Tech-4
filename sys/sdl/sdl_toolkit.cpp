// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <cstdio>
#include <string>

#include "../sys_toolkit.h"
#include "sdl_native.h"

/*
==============================================================================

    The window of a program without the engine, on SDL

==============================================================================
*/

class idToolkitWindowSDL final : public idToolkitWindow {
public:
	explicit idToolkitWindowSDL( SDL_Window *window ) : window( window ) {}
	~idToolkitWindowSDL() override;

	double Time() override {
		return static_cast<double>( SDL_GetTicksNS() ) * 1e-9;
	}
	void SetCursor( kitCursor_t cursor ) override;
	void SetTextInput( const kitRect_t *caret ) override;
	void SetClipboard( std::string_view text ) override;
	void RequestPaste() override;

	viewSize_t Size() override;
	nativeWindow_t Native() override { return SDLWindow_GetNative( window ); }
	void Run( idClient &client ) override;

private:
	static constexpr size_t NUM_CURSORS =
		static_cast<size_t>( kitCursor_t::FORBIDDEN ) + 1;

	SDL_Window *window;
	SDL_Cursor *cursors[NUM_CURSORS] = {};
	idClient   *client = nullptr;
	bool        closed = false;

	void Translate( const SDL_Event &event );
	void TranslateMouse( const SDL_Event &event );
	kitVec_t Position( float x, float y ) const;
};

std::unique_ptr<idToolkitWindow> idToolkitWindow::Open(
	const char *title, int width, int height ) {
	// an input method shows its text in the field, not in a window
	SDL_SetHint( SDL_HINT_IME_IMPLEMENTED_UI, "composition" );

	if ( !SDL_Init( SDL_INIT_VIDEO ) ) {
		fprintf( stderr, "SDL: %s\n", SDL_GetError() );
		return nullptr;
	}

	const float scale = SDL_GetDisplayContentScale( SDL_GetPrimaryDisplay() );
	const auto  scaled = [&]( int size ) {
        return static_cast<int>( std::lround(
            static_cast<float>( size ) * std::max( scale, 1.0f ) ) );
	};
	SDL_Window *window =
		SDL_CreateWindow( title, scaled( width ), scaled( height ),
			SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY );
	if ( !window ) {
		fprintf( stderr, "SDL: %s\n", SDL_GetError() );
		SDL_Quit();
		return nullptr;
	}
	return std::make_unique<idToolkitWindowSDL>( window );
}

idToolkitWindowSDL::~idToolkitWindowSDL() {
	for ( SDL_Cursor *cursor : cursors ) {
		SDL_DestroyCursor( cursor );
	}
	SDL_DestroyWindow( window );
	SDL_Quit();
}

/*
==============================================================================

    What the toolkit asks for

==============================================================================
*/

void idToolkitWindowSDL::SetCursor( kitCursor_t cursor ) {
	static constexpr SDL_SystemCursor NAMES[] = {
		SDL_SYSTEM_CURSOR_DEFAULT,
		SDL_SYSTEM_CURSOR_POINTER,
		SDL_SYSTEM_CURSOR_TEXT,
		SDL_SYSTEM_CURSOR_EW_RESIZE,
		SDL_SYSTEM_CURSOR_NS_RESIZE,
		SDL_SYSTEM_CURSOR_CROSSHAIR,
		SDL_SYSTEM_CURSOR_NOT_ALLOWED,
	};
	static_assert( std::size( NAMES ) == NUM_CURSORS );

	const auto index = static_cast<size_t>( cursor );
	if ( !cursors[index] ) {
		cursors[index] = SDL_CreateSystemCursor( NAMES[index] );
	}
	SDL_SetCursor( cursors[index] );
}

void idToolkitWindowSDL::SetTextInput( const kitRect_t *caret ) {
	if ( !caret ) {
		SDL_StopTextInput( window );
		return;
	}

	// SDL wants window coordinates, which are not pixels everywhere
	const float    density = SDL_GetWindowPixelDensity( window );
	const SDL_Rect area = { static_cast<int>( caret->x / density ),
		static_cast<int>( caret->y / density ),
		static_cast<int>( std::ceil( caret->w / density ) ),
		static_cast<int>( std::ceil( caret->h / density ) ) };
	SDL_SetTextInputArea( window, &area, 0 );
	if ( !SDL_TextInputActive( window ) ) {
		SDL_StartTextInput( window );
	}
}

void idToolkitWindowSDL::SetClipboard( std::string_view text ) {
	SDL_SetClipboardText( std::string( text ).c_str() );
}

void idToolkitWindowSDL::RequestPaste() {
	char *text = SDL_GetClipboardText();
	client->Event( { .type = kitEventType_t::PASTE, .text = text } );
	SDL_free( text );
}

idToolkitWindow::viewSize_t idToolkitWindowSDL::Size() {
	viewSize_t size;
	SDL_GetWindowSizeInPixels( window, &size.width, &size.height );

	const float scale = SDL_GetWindowDisplayScale( window );
	size.scale = scale > 0.0f ? scale : 1.0f;
	return size;
}

/*
==============================================================================

    Events

==============================================================================
*/

static uint8_t TranslateModifiers( SDL_Keymod state ) {
	int modifiers = 0;
	modifiers |= state & SDL_KMOD_SHIFT ? KIT_SHIFT : 0;
	modifiers |= state & SDL_KMOD_CTRL ? KIT_CTRL : 0;
	modifiers |= state & SDL_KMOD_ALT ? KIT_ALT : 0;
	return static_cast<uint8_t>( modifiers );
}

static uint16_t TranslateKey( const SDL_KeyboardEvent &event ) {
	switch ( event.key ) {
		case SDLK_RETURN:
		case SDLK_KP_ENTER: return KIT_KEY_ENTER;
		case SDLK_ESCAPE: return KIT_KEY_ESCAPE;
		case SDLK_TAB:
		case SDLK_LEFT_TAB: return KIT_KEY_TAB;
		case SDLK_BACKSPACE: return KIT_KEY_BACKSPACE;
		case SDLK_DELETE: return KIT_KEY_DELETE;
		case SDLK_LEFT: return KIT_KEY_LEFT;
		case SDLK_RIGHT: return KIT_KEY_RIGHT;
		case SDLK_UP: return KIT_KEY_UP;
		case SDLK_DOWN: return KIT_KEY_DOWN;
		case SDLK_HOME: return KIT_KEY_HOME;
		case SDLK_END: return KIT_KEY_END;
		case SDLK_PAGEUP: return KIT_KEY_PAGE_UP;
		case SDLK_PAGEDOWN: return KIT_KEY_PAGE_DOWN;
		case SDLK_APPLICATION:
		case SDLK_MENU: return KIT_KEY_MENU;
		default: break;
	}
	if ( event.key >= SDLK_F1 && event.key <= SDLK_F12 ) {
		return static_cast<uint16_t>( KIT_KEY_F1 + event.key - SDLK_F1 );
	}

	if ( event.key >= 'a' && event.key <= 'z' ) {
		return static_cast<uint16_t>( event.key - 'a' + 'A' );
	}
	if ( event.key >= ' ' && event.key < 0x7f ) {
		return static_cast<uint16_t>( event.key );
	}

	// another alphabet: what is printed on the key as well
	if ( event.scancode >= SDL_SCANCODE_A
		&& event.scancode <= SDL_SCANCODE_Z ) {
		return static_cast<uint16_t>( event.scancode - SDL_SCANCODE_A + 'A' );
	}
	return KIT_KEY_NONE;
}

// SDL counts in window coordinates
kitVec_t idToolkitWindowSDL::Position( float x, float y ) const {
	const float density = SDL_GetWindowPixelDensity( window );
	return { std::floor( x * density ), std::floor( y * density ) };
}

void idToolkitWindowSDL::TranslateMouse( const SDL_Event &event ) {
	kitEvent_t translated;
	translated.modifiers = TranslateModifiers( SDL_GetModState() );

	switch ( event.type ) {
		case SDL_EVENT_MOUSE_MOTION:
			translated.type = kitEventType_t::MOUSE_MOVE;
			translated.position = Position( event.motion.x, event.motion.y );
			break;

		case SDL_EVENT_MOUSE_WHEEL:
			translated.type = kitEventType_t::WHEEL;
			translated.position =
				Position( event.wheel.mouse_x, event.wheel.mouse_y );
			translated.wheel = { event.wheel.x, -event.wheel.y };
			break;

		default:
			translated.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
				? kitEventType_t::MOUSE_DOWN
				: kitEventType_t::MOUSE_UP;
			translated.position = Position( event.button.x, event.button.y );
			translated.clicks = event.button.clicks;
			switch ( event.button.button ) {
				case SDL_BUTTON_LEFT:
					translated.button = kitButton_t::LEFT;
					break;
				case SDL_BUTTON_MIDDLE:
					translated.button = kitButton_t::MIDDLE;
					break;
				case SDL_BUTTON_RIGHT:
					translated.button = kitButton_t::RIGHT;
					break;
				default: return;
			}
	}
	client->Event( std::move( translated ) );
}

void idToolkitWindowSDL::Translate( const SDL_Event &event ) {
	switch ( event.type ) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED: closed = client->Close(); break;

		case SDL_EVENT_WINDOW_EXPOSED: client->Expose(); break;
		case SDL_EVENT_WINDOW_MOUSE_LEAVE:
			client->Event( { .type = kitEventType_t::MOUSE_LEAVE } );
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			client->Event( { .type = kitEventType_t::LEAVE } );
			break;

		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_WHEEL:
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP: TranslateMouse( event ); break;

		case SDL_EVENT_KEY_DOWN:
			client->Event( { .type = kitEventType_t::KEY_DOWN,
				.key = TranslateKey( event.key ),
				.modifiers = TranslateModifiers( event.key.mod ) } );
			break;

		case SDL_EVENT_KEY_UP:
			client->Event( { .type = kitEventType_t::KEY_UP,
				.key = TranslateKey( event.key ),
				.modifiers = TranslateModifiers( event.key.mod ) } );
			break;

		case SDL_EVENT_TEXT_INPUT:
			client->Event(
				{ .type = kitEventType_t::TEXT, .text = event.text.text } );
			break;

		case SDL_EVENT_TEXT_EDITING: {
			// SDL counts characters, and -1 is at the end
			kitEvent_t composed = { .type = kitEventType_t::COMPOSE,
				.text = event.edit.text };
			composed.caret = composed.text.size();
			if ( event.edit.start >= 0 ) {
				const char *at = composed.text.c_str();
				for ( int i = 0; i < event.edit.start && *at; i++ ) {
					SDL_StepUTF8( &at, nullptr );
				}
				composed.caret = at - composed.text.c_str();
			}
			client->Event( std::move( composed ) );
			break;
		}

		default: break;
	}
}

/*
================
idToolkitWindowSDL::Run

Sleeps until there is an event, or until the program wants to wake
================
*/
void idToolkitWindowSDL::Run( idClient &newClient ) {
	client = &newClient;

	while ( !closed && !client->WantsToQuit() ) {
		client->Frame();

		SDL_Event    event;
		const double wait = client->NextWake() - Time();
		const bool   hasEvent = wait > 1e6
			  ? SDL_WaitEvent( &event )
			  : SDL_WaitEventTimeout( &event,
					static_cast<Sint32>(
                      std::ceil( std::max( wait, 0.0 ) * 1000.0 ) ) );

		if ( hasEvent ) {
			do {
				Translate( event );
			} while ( SDL_PollEvent( &event ) );
		}
	}
}
