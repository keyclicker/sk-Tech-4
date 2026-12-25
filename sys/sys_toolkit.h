// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include "../toolkit/KitPlatform.h"
#include "native_window.h"

/*
==============================================================================

    A window for a program without the engine

    The program is called when there is something to do, and only then: it
    waits for events between two pictures. sdl/sdl_toolkit.cpp has the one for
    the desktop, web/web_toolkit.cpp the one for a page.

==============================================================================
*/

class idToolkitWindow : public idKitPlatform {
public:
	class idClient {
	public:
		virtual ~idClient() = default;

		virtual void Event( kitEvent_t event ) = 0;

		// Draw, if anything has changed
		virtual void Frame() = 0;

		// When Frame wants to be called without an event
		virtual double NextWake() = 0;

		// What was drawn is lost
		virtual void Expose() = 0;

		virtual bool WantsToQuit() = 0;

		// The user closes the window. False if it has to stay, to ask
		virtual bool Close() { return true; }
	};

	struct viewSize_t {
		int   width = 0; // pixels
		int   height = 0;
		float scale = 1.0f; // pixels of a unit
	};

	// Null if there is no window, and the reason on stderr. The page has a
	// canvas already, which is as large as it wants
	static std::unique_ptr<idToolkitWindow> Open(
		const char *title, int width, int height );

	virtual viewSize_t Size() = 0;
	virtual nativeWindow_t Native() = 0;

	// Until the window is closed. In a page it returns at once and the
	// browser goes on, so nothing here may be gone when main is
	virtual void Run( idClient &client ) = 0;
};
