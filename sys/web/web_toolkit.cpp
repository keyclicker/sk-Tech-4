// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

#include <emscripten/em_macros.h>
#include <emscripten/html5.h>

#include "../sys_toolkit.h"

/*
==============================================================================

    The window of a program without the engine, on a canvas

    Text comes through a field that nobody sees, at the place of the caret. It
    is what an input method and the clipboard of a browser work with.

==============================================================================
*/

static constexpr const char *SELECTOR = "#canvas";

// web_toolkit.js
extern "C" {
void Web_OpenField();
void Web_PlaceField( double x, double y );
void Web_LeaveField();
void Web_WatchSize();
void Web_SetCursor( const char *name );
void Web_HoldMouse( bool isHeld );
void Web_WriteClipboard( const char *text );
void Web_ReadClipboard();
bool Web_IsMac();
}

/*
==============================================================================

    idToolkitWindowWeb

==============================================================================
*/

class idToolkitWindowWeb final : public idToolkitWindow {
public:
	idToolkitWindowWeb();

	double Time() override { return emscripten_get_now() * 0.001; }
	void SetCursor( kitCursor_t cursor ) override;
	void HoldMouse( bool isHeld ) override {
		isMouseHeld = isHeld;
		Web_HoldMouse( isHeld );
	}
	void SetTextInput( const kitRect_t *caret ) override;
	void SetClipboard( std::string_view text ) override {
		Web_WriteClipboard( std::string( text ).c_str() );
	}
	void RequestPaste() override { Web_ReadClipboard(); }

	viewSize_t Size() override;
	nativeWindow_t Native() override {
		return { .system = windowSystem_t::CANVAS, .canvas = SELECTOR };
	}
	void Run( idClient &newClient ) override;

	void Send( kitEvent_t event );
	void Schedule(); // a frame, with the next picture of the browser
	void Expose();

private:
	idClient *client = nullptr;
	bool      scheduled = false;
	long      timer = 0;
	bool      isMac = Web_IsMac();
	bool      isMouseHeld = false;
	kitVec_t  mouse; // in pixels, beyond the canvas while it is held

	void Frame();

	static EM_BOOL OnMouse(
		int type, const EmscriptenMouseEvent *event, void *data );
	static EM_BOOL OnWheel(
		int type, const EmscriptenWheelEvent *event, void *data );
	static EM_BOOL OnKey(
		int type, const EmscriptenKeyboardEvent *event, void *data );
	static EM_BOOL OnBlur(
		int type, const EmscriptenFocusEvent *event, void *data );

	uint8_t Modifiers( bool ctrl, bool shift, bool alt, bool meta ) const;
};

// what the functions below are called for
static idToolkitWindowWeb *webWindow;

std::unique_ptr<idToolkitWindow> idToolkitWindow::Open(
	const char *title, int, int ) {
	emscripten_set_window_title( title );
	return std::make_unique<idToolkitWindowWeb>();
}

idToolkitWindowWeb::idToolkitWindowWeb() {
	webWindow = this;
	Web_OpenField();
}

void idToolkitWindowWeb::Run( idClient &newClient ) {
	client = &newClient;

	// a drag goes on outside of the canvas
	const char *window = EMSCRIPTEN_EVENT_TARGET_WINDOW;
	emscripten_set_mousedown_callback( SELECTOR, this, false, OnMouse );
	emscripten_set_mousemove_callback( window, this, false, OnMouse );
	emscripten_set_mouseup_callback( window, this, false, OnMouse );
	emscripten_set_mouseleave_callback( SELECTOR, this, false, OnMouse );
	emscripten_set_wheel_callback( SELECTOR, this, false, OnWheel );
	emscripten_set_keydown_callback( window, this, false, OnKey );
	emscripten_set_keyup_callback( window, this, false, OnKey );
	emscripten_set_blur_callback( window, this, false, OnBlur );

	Web_WatchSize(); // calls back at once, for the first frame
}

/*
==============================================================================

    Frames

    The browser is asked for one when something has happened. Nothing runs
    in between.

==============================================================================
*/

void idToolkitWindowWeb::Schedule() {
	if ( scheduled || !client ) {
		return;
	}
	scheduled = true;
	emscripten_request_animation_frame(
		[]( double, void *data ) -> EM_BOOL {
			static_cast<idToolkitWindowWeb *>( data )->Frame();
			return false;
		},
		this );
}

void idToolkitWindowWeb::Frame() {
	scheduled = false;
	client->Frame();
	if ( client->WantsToQuit() ) {
		_Exit( EXIT_SUCCESS );
	}

	emscripten_clear_timeout( timer );
	const double wait = client->NextWake() - Time();
	if ( wait <= 0.0 ) {
		Schedule();
	} else if ( wait < 1e6 ) {
		timer = emscripten_set_timeout(
			[]( void *data ) {
				static_cast<idToolkitWindowWeb *>( data )->Schedule();
			},
			std::ceil( wait * 1000.0 ), this );
	}
}

void idToolkitWindowWeb::Expose() {
	client->Expose();
	Schedule();
}

void idToolkitWindowWeb::Send( kitEvent_t event ) {
	client->Event( std::move( event ) );
	Schedule();
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void Web_Resized() {
	webWindow->Expose();
}

// kind is one of web_toolkit.js
EMSCRIPTEN_KEEPALIVE void Web_Text(
	int kind, const char *text, const char *beforeCaret ) {
	static constexpr kitEventType_t TYPES[] = { kitEventType_t::TEXT,
		kitEventType_t::COMPOSE, kitEventType_t::PASTE };

	webWindow->Send( { .type = TYPES[kind],
		.text = text,
		.caret = std::string_view( beforeCaret ).size() } );
}

} // extern "C"

/*
==============================================================================

    What the toolkit asks for

==============================================================================
*/

void idToolkitWindowWeb::SetCursor( kitCursor_t cursor ) {
	static constexpr const char *NAMES[] = {
		"default",
		"pointer",
		"text",
		"ew-resize",
		"ns-resize",
		"crosshair",
		"not-allowed",
	};
	Web_SetCursor( NAMES[static_cast<size_t>( cursor )] );
}

void idToolkitWindowWeb::SetTextInput( const kitRect_t *caret ) {
	const double ratio = emscripten_get_device_pixel_ratio();
	if ( caret ) {
		Web_PlaceField( caret->x / ratio, caret->y / ratio );
	} else {
		Web_LeaveField();
	}
}

idToolkitWindow::viewSize_t idToolkitWindowWeb::Size() {
	viewSize_t size;
	emscripten_get_canvas_element_size( SELECTOR, &size.width, &size.height );
	size.scale = static_cast<float>( emscripten_get_device_pixel_ratio() );
	return size;
}

/*
==============================================================================

    Events

==============================================================================
*/

uint8_t idToolkitWindowWeb::Modifiers(
	bool ctrl, bool shift, bool alt, bool meta ) const {
	int modifiers = 0;
	modifiers |= ( isMac ? meta : ctrl ) ? KIT_CTRL : 0;
	modifiers |= shift ? KIT_SHIFT : 0;
	modifiers |= alt ? KIT_ALT : 0;
	return static_cast<uint8_t>( modifiers );
}

EM_BOOL idToolkitWindowWeb::OnMouse(
	int type, const EmscriptenMouseEvent *event, void *data ) {
	auto        *self = static_cast<idToolkitWindowWeb *>( data );
	const double ratio = emscripten_get_device_pixel_ratio();

	if ( self->isMouseHeld ) {
		self->mouse = self->mouse
			+ kitVec_t{ static_cast<float>( event->movementX * ratio ),
				  static_cast<float>( event->movementY * ratio ) };
	} else {
		self->mouse = { static_cast<float>(
							std::floor( event->clientX * ratio ) ),
			static_cast<float>( std::floor( event->clientY * ratio ) ) };
	}

	kitEvent_t translated;
	translated.position = self->mouse;
	translated.modifiers = self->Modifiers(
		event->ctrlKey, event->shiftKey, event->altKey, event->metaKey );
	translated.button = event->button == 1 ? kitButton_t::MIDDLE
		: event->button == 2               ? kitButton_t::RIGHT
										   : kitButton_t::LEFT;

	switch ( type ) {
		case EMSCRIPTEN_EVENT_MOUSEDOWN: {
			translated.type = kitEventType_t::MOUSE_DOWN;
			break;
		}
		case EMSCRIPTEN_EVENT_MOUSEUP:
			translated.type = kitEventType_t::MOUSE_UP;
			break;
		case EMSCRIPTEN_EVENT_MOUSELEAVE:
			// the window still tells about a drag
			if ( event->buttons ) {
				return false;
			}
			translated.type = kitEventType_t::MOUSE_LEAVE;
			break;
		default: translated.type = kitEventType_t::MOUSE_MOVE; break;
	}

	// a browser counts clicks where C can't see it
	if ( type == EMSCRIPTEN_EVENT_MOUSEDOWN ) {
		static double   lastTime;
		static kitVec_t lastPlace;
		static int      clicks;

		const double now = self->Time();
		const bool   again = now - lastTime < 0.4
			&& ( translated.position - lastPlace ).Length() < 4.0f * ratio;
		clicks = again ? clicks + 1 : 1;
		lastTime = now;
		lastPlace = translated.position;
		translated.clicks = clicks;
	}
	self->Send( std::move( translated ) );

	// the field keeps the keyboard, and nothing is selected in the page
	return type == EMSCRIPTEN_EVENT_MOUSEDOWN;
}

EM_BOOL idToolkitWindowWeb::OnWheel(
	int, const EmscriptenWheelEvent *event, void *data ) {
	auto        *self = static_cast<idToolkitWindowWeb *>( data );
	const double ratio = emscripten_get_device_pixel_ratio();

	if ( event->mouse.ctrlKey ) {
		return false; // the browser's zoom
	}

	// one step of a wheel is 100 to 120 pixels, or three lines
	const double step = event->deltaMode == DOM_DELTA_PIXEL ? 1.0 / 100.0
		: event->deltaMode == DOM_DELTA_LINE                ? 1.0 / 3.0
															: 5.0;
	self->Send( { .type = kitEventType_t::WHEEL,
		.position = { static_cast<float>( event->mouse.clientX * ratio ),
			static_cast<float>( event->mouse.clientY * ratio ) },
		.wheel = { static_cast<float>( event->deltaX * step ),
			static_cast<float>( event->deltaY * step ) },
		.modifiers =
			self->Modifiers( event->mouse.ctrlKey, event->mouse.shiftKey,
				event->mouse.altKey, event->mouse.metaKey ) } );
	return true;
}

static uint16_t TranslateKey( const EmscriptenKeyboardEvent &event ) {
	static constexpr std::pair<std::string_view, uint16_t> KEYS[] = {
		{ "Enter", KIT_KEY_ENTER },
		{ "Escape", KIT_KEY_ESCAPE },
		{ "Tab", KIT_KEY_TAB },
		{ "Backspace", KIT_KEY_BACKSPACE },
		{ "Delete", KIT_KEY_DELETE },
		{ "ArrowLeft", KIT_KEY_LEFT },
		{ "ArrowRight", KIT_KEY_RIGHT },
		{ "ArrowUp", KIT_KEY_UP },
		{ "ArrowDown", KIT_KEY_DOWN },
		{ "Home", KIT_KEY_HOME },
		{ "End", KIT_KEY_END },
		{ "PageUp", KIT_KEY_PAGE_UP },
		{ "PageDown", KIT_KEY_PAGE_DOWN },
		{ "ContextMenu", KIT_KEY_MENU },
	};

	const std::string_view key = event.key;
	const std::string_view code = event.code;

	for ( const auto &[name, translated] : KEYS ) {
		if ( key == name ) {
			return translated;
		}
	}
	if ( key.size() > 1 && key[0] == 'F' && key[1] >= '1' && key[1] <= '9' ) {
		const int number = atoi( event.key + 1 );
		return number <= 12 ? static_cast<uint16_t>( KIT_KEY_F1 + number - 1 )
							: KIT_KEY_NONE;
	}

	// a letter as it is, one of another alphabet by its place
	if ( key.size() == 1 && key[0] >= 'a' && key[0] <= 'z' ) {
		return static_cast<uint16_t>( key[0] - 'a' + 'A' );
	}
	if ( code.size() == 4 && code.starts_with( "Key" )
		&& !( key.size() == 1 && key[0] >= 'A' && key[0] <= 'Z' ) ) {
		return static_cast<uint16_t>( code[3] );
	}
	if ( code.size() == 6 && code.starts_with( "Digit" ) ) {
		return static_cast<uint16_t>( code[5] );
	}
	return key.size() == 1 ? static_cast<uint16_t>( key[0] )
						   : static_cast<uint16_t>( KIT_KEY_NONE );
}

EM_BOOL idToolkitWindowWeb::OnKey(
	int type, const EmscriptenKeyboardEvent *event, void *data ) {
	auto         *self = static_cast<idToolkitWindowWeb *>( data );
	const uint8_t modifiers = self->Modifiers(
		event->ctrlKey, event->shiftKey, event->altKey, event->metaKey );
	const uint16_t key = TranslateKey( *event );

	if ( type == EMSCRIPTEN_EVENT_KEYUP ) {
		self->Send( { .type = kitEventType_t::KEY_UP,
			.key = key,
			.modifiers = modifiers } );
		return false;
	}

	// The browser's own: reload, full screen, its tools, its tabs. And a paste,
	// which it answers with an event of its own
	const bool command = modifiers & KIT_CTRL;
	const bool shift = modifiers & KIT_SHIFT;
	if ( key == KIT_KEY_F1 + 4 || key == KIT_KEY_F1 + 10 || key == KIT_KEY_F12
		|| ( command
			&& ( key == 'V' || key == 'R' || key == 'T' || key == 'W'
				|| key == 'N' || key == 'L'
				|| ( shift && ( key == 'I' || key == 'J' ) ) ) ) ) {
		return false;
	}
	self->Send( { .type = kitEventType_t::KEY_DOWN,
		.key = key,
		.modifiers = modifiers } );

	// what types goes on to the field
	const bool types = !command && key < KIT_KEY_ENTER;
	return !types;
}

EM_BOOL idToolkitWindowWeb::OnBlur(
	int, const EmscriptenFocusEvent *, void *data ) {
	static_cast<idToolkitWindowWeb *>( data )->Send(
		{ .type = kitEventType_t::LEAVE } );
	return false;
}
