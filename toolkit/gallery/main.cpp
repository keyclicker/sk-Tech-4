// SPDX-License-Identifier: GPL-3.0-or-later
//
// All of the toolkit to look at, in a window or a page:
//
//   sktech4-toolkit                     a window
//   sktech4-toolkit --script <file>     no window, do what the file says
//   sktech4-toolkit --measure           no window, how long a picture takes
//
// A script has the commands of idKitRobot, and
//
//   picture <file.png>    tree <file.json>    wait <seconds>
//   size <width> <height>    scale <1.25>    theme <dark|light>
//   page <0..2>    areas <x0.5(0,3)>
//
// `-` as its name is the standard input. An exit code of 77 is "no GPU".

#include <cstdio>
#include <cstdlib>
#include <string_view>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "../../sys/sys_toolkit.h"
#include "../webgpu/KitSurface.h"
#include "GalleryScript.h"
#include "GalleryView.h"

/*
==============================================================================

    In a window

==============================================================================
*/

class idGalleryWindow final : public idToolkitWindow::idClient {
public:
	idGalleryWindow( std::unique_ptr<idToolkitWindow> newWindow,
		std::unique_ptr<idKitDevice>                  newDevice )
		: window( std::move( newWindow ) ),
		  device( std::move( newDevice ) ),
		  surface( *device, window->Native() ),
		  view( *window, *device, surface.Format() ) {}

	void Run() { window->Run( *this ); }

	void Event( kitEvent_t event ) override {
		view.Ui().Event( std::move( event ) );
	}
	void Frame() override;
	void Expose() override { exposed = true; }
	bool WantsToQuit() override { return view.Gallery().WantsToQuit(); }

	double NextWake() override {
		constexpr double SOON = 0.05;
		return exposed ? window->Time() + SOON : view.Ui().NextWake();
	}

	idGalleryView &View() { return view; }
	int NumFrames() const { return numFrames; }

private:
	std::unique_ptr<idToolkitWindow> window;
	std::unique_ptr<idKitDevice>     device;
	idKitSurface                     surface;
	idGalleryView                    view;
	bool                             exposed = true;
	int                              numFrames = 0;
};

void idGalleryWindow::Frame() {
	if ( !exposed && !view.Ui().NeedsFrame() ) {
		return;
	}

	const idToolkitWindow::viewSize_t size = window->Size();
	view.SetView( size.width, size.height, size.scale );
	view.Update();
	view.Prepare();
	exposed = !surface.Draw( size.width, size.height,
		[&]( WGPURenderPassEncoder pass ) { view.Draw( pass ); } );
	numFrames++;

	if ( !device->Error().empty() ) {
		fprintf( stderr, "WebGPU: %s\n", device->Error().c_str() );
		exit( EXIT_FAILURE );
	}
}

// a page goes on after main
static std::unique_ptr<idGalleryWindow> galleryWindow;

static void RunWindow() {
	idKitDevice::Request(
		[]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( !device ) {
				fprintf( stderr, "WebGPU: %s\n", error.c_str() );
				return;
			}
			std::unique_ptr<idToolkitWindow> window =
				idToolkitWindow::Open( "sk-Tech 4 toolkit", 1280, 800 );
			if ( !window ) {
				return;
			}
			galleryWindow = std::make_unique<idGalleryWindow>(
				std::move( window ), std::move( device ) );
			galleryWindow->Run();
		} );
}

/*
==============================================================================

    What a test in a browser asks

==============================================================================
*/

#ifdef __EMSCRIPTEN__

extern "C" {

EMSCRIPTEN_KEEPALIVE const char *Gallery_Tree() {
	static std::string json;
	json = galleryWindow ? galleryWindow->View().Ui().Tree().ToJson() : "";
	return json.c_str();
}

EMSCRIPTEN_KEEPALIVE int Gallery_NumFrames() {
	return galleryWindow ? galleryWindow->NumFrames() : 0;
}

} // extern "C"

int main() {
	RunWindow();
	emscripten_exit_with_live_runtime();
}

#else

int main( int argc, char **argv ) {
	const std::string_view mode = argc > 1 ? argv[1] : "";

	if ( argc == 1 ) {
		RunWindow();
		const bool opened = galleryWindow != nullptr;
		galleryWindow.reset();
		return opened ? EXIT_SUCCESS : EXIT_FAILURE;
	}
	if ( mode == "--script" && argc == 3 ) {
		return Gallery_RunScript( argv[2] );
	}
	if ( mode == "--measure" && argc == 2 ) {
		return Gallery_Measure();
	}
	printf( "usage: sktech4-toolkit [--script <file> | --measure]\n" );
	return EXIT_FAILURE;
}

#endif
