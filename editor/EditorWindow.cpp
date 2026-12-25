// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../sys/sys_tool.h"
#include "EditorWindow.h"

idEditorWindow::idEditorWindow( std::unique_ptr<idToolkitWindow> newWindow,
	std::unique_ptr<idKitDevice> newDevice, const editorStart_t &start )
	: window( std::move( newWindow ) ),
	  device( std::move( newDevice ) ),
	  surface( *device, window->Native() ),
	  editor( *device, start.settings, start.isVerbose ),
	  view( *window, *device, surface.Format(), editor ) {
	editor.Start( start.map );
}

bool idEditorWindow::Close() {
	editor.Quit();
	view.Ui().Invalidate();
	return editor.WantsToQuit();
}

double idEditorWindow::NextWake() {
	constexpr double SOON = 0.05;

	if ( editor.IsMoving() || editor.HasWork() || view.Ui().NeedsFrame() ) {
		return window->Time();
	}
	return exposed ? window->Time() + SOON
				   : std::min( view.Ui().NextWake(), editor.NextRest() );
}

/*
================
idEditorWindow::Frame
================
*/
void idEditorWindow::Frame() {
	if ( editor.Rest( window->Time() ) ) {
		view.Ui().Invalidate();
	}
	if ( !exposed && !editor.IsMoving() && !view.Ui().NeedsFrame() ) {
		return;
	}

	const idToolkitWindow::viewSize_t size = window->Size();
	view.SetView( size.width, size.height, size.scale );
	view.Update();
	view.Prepare();
	exposed = !surface.Draw(
		size.width, size.height, [&]( auto pass ) { view.Draw( pass ); } );
	numFrames++;

	if ( !device->Error().empty() ) {
		fprintf( stderr, "WebGPU: %s\n", device->Error().c_str() );
		Sys_ExitTool( EXIT_FAILURE );
	}

	// the user has seen what it is
	if ( !exposed && editor.HasWork() ) {
		editor.DoWork();
		view.Ui().Invalidate();
	}
}
