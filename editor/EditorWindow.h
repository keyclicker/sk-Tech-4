// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../sys/sys_toolkit.h"
#include "../toolkit/webgpu/KitSurface.h"
#include "EditorStart.h"
#include "webgpu/EditorView.h"

/*
==============================================================================

    The editor in a window, or on the canvas of a page

    It draws when there is something new to see, and gives the editor time for
    its work after the user has seen that it goes on.

==============================================================================
*/

class idEditorWindow final : public idToolkitWindow::idClient {
public:
	idEditorWindow( std::unique_ptr<idToolkitWindow> newWindow,
		std::unique_ptr<idKitDevice> newDevice, const editorStart_t &start );

	// Until the user quits. In a page it returns at once, and this has to stay
	void Run() { window->Run( *this ); }

	void Event( kitEvent_t event ) override {
		view.Ui().Event( std::move( event ) );
	}
	void Frame() override;
	void Expose() override { exposed = true; }
	bool WantsToQuit() override { return editor.WantsToQuit(); }
	bool Close() override; // it asks in the window
	double NextWake() override;

	// For whoever looks at it from outside
	idKit &Ui() { return view.Ui(); }
	idEditor &Editor() { return editor; }
	int NumFrames() const { return numFrames; }

private:
	std::unique_ptr<idToolkitWindow> window;
	std::unique_ptr<idKitDevice>     device;
	idKitSurface                     surface;
	idEditor                         editor;
	idEditorView                     view;
	bool                             exposed = true;
	int                              numFrames = 0;
};
