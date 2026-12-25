// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "KitTypes.h"

/*
==============================================================================

    What the toolkit and the platform need from each other

    The platform sends events and does a few things that only it can. sys/
    has one for SDL and one for the canvas of a page, tests have their own.

==============================================================================
*/

enum class kitEventType_t : uint8_t {
	NONE,
	MOUSE_MOVE,
	MOUSE_LEAVE, // of the window
	MOUSE_DOWN,
	MOUSE_UP,
	WHEEL,
	KEY_DOWN, // again and again while it is held
	KEY_UP,
	TEXT,    // what a key, or the end of a composition, has typed
	COMPOSE, // what an input method has so far, empty when it is done
	PASTE,   // the answer to RequestPaste, or the user pasted by a menu
	LEAVE    // another window has the keyboard now
};

enum class kitButton_t : uint8_t {
	LEFT,
	MIDDLE,
	RIGHT
};

// Letters and digits are their own code, 'A' and '0'. On a keyboard with
// another alphabet the platform tells the Latin letter of the key, so that
// ctrl+C is where it always was
enum kitKey_t : uint16_t {
	KIT_KEY_NONE = 0,
	KIT_KEY_SPACE = ' ',

	KIT_KEY_ENTER = 256,
	KIT_KEY_ESCAPE,
	KIT_KEY_TAB,
	KIT_KEY_BACKSPACE,
	KIT_KEY_DELETE,
	KIT_KEY_LEFT,
	KIT_KEY_RIGHT,
	KIT_KEY_UP,
	KIT_KEY_DOWN,
	KIT_KEY_HOME,
	KIT_KEY_END,
	KIT_KEY_PAGE_UP,
	KIT_KEY_PAGE_DOWN,
	KIT_KEY_MENU, // the context menu
	KIT_KEY_F1,   // to F12
	KIT_KEY_F12 = KIT_KEY_F1 + 11
};

enum kitModifier_t : uint8_t {
	KIT_SHIFT = 1 << 0,
	KIT_CTRL = 1 << 1, // the command key of a Mac
	KIT_ALT = 1 << 2
};

struct kitEvent_t {
	kitEventType_t type = kitEventType_t::NONE;

	kitVec_t    position; // of the mouse
	kitVec_t    wheel;    // in lines, down and right are positive
	kitButton_t button = kitButton_t::LEFT;
	int         clicks = 1; // 2 for the second press of a double click

	uint16_t key = KIT_KEY_NONE;
	uint8_t  modifiers = 0;

	std::string text;      // TEXT, COMPOSE, PASTE
	size_t      caret = 0; // in the text of COMPOSE
};

enum class kitCursor_t : uint8_t {
	ARROW,
	HAND,
	TEXT,
	RESIZE_X,
	RESIZE_Y,
	CROSS,
	FORBIDDEN
};

class idKitPlatform {
public:
	virtual ~idKitPlatform() = default;

	// seconds since some moment
	virtual double Time() = 0;

	virtual void SetCursor( kitCursor_t cursor ) = 0;

	// While a button is held: the mouse goes on where the screen ends, and
	// comes back to where it was. Not every platform can
	virtual void HoldMouse( bool isHeld ) {}

	// Text goes to the caret there, an input method opens beside it. Nobody
	// takes text if it is null
	virtual void SetTextInput( const kitRect_t *caret ) = 0;

	virtual void SetClipboard( std::string_view text ) = 0;

	// The text comes as an event. A browser asks the user first
	virtual void RequestPaste() = 0;
};
