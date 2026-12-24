// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../cli/ToolEngine.h"

/*
==============================================================================

    The engine in the editor

    What sk4 starts, and with it the renderer and the code of the game: they
    know what an entity looks like. There is no session, no console, no input
    and no sound, and nothing of it has a window.

    Before it starts the renderer has to know the device, see
    EditorDrawing_ShareDevice.

==============================================================================
*/

class idEditorEngine final : public idToolEngine {
public:
	explicit idEditorEngine( bool isVerbose ) : idToolEngine( isVerbose ) {}
	~idEditorEngine() override;

	// All of it at the first call, whatever is needed
	std::expected<void, editError_t> Start(
		editNeeds_t needs, const editVariables_t &variables ) override;

private:
	bool hasStarted = false;
	bool isBroken = false; // it is not worth another try

	void StartAll( const editVariables_t &variables );
};
