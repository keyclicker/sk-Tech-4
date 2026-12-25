// SPDX-License-Identifier: GPL-3.0-or-later
//
// The level editor in a page, see "In a page" in docs/editor.md:
//
//   sktech4-editor [<map>]
//
// web/editor/main.js has put the game and the project where it looks for them.

#include "../precompiled.h"

#include <emscripten.h>

#include "../../sys/sys_tool.h"
#include "../EditorWindow.h"

// where the page mounts them
static constexpr const char *DATA = "/data";
static constexpr const char *PROJECT = "/project";

// a page goes on after main
static std::unique_ptr<idEditorWindow> pageWindow;

static void Open(
	std::unique_ptr<idKitDevice> device, const editorStart_t &start ) {
	pageWindow = std::make_unique<idEditorWindow>(
		idToolkitWindow::Open( "sk-Tech 4 editor", 0, 0 ), std::move( device ),
		start );
	pageWindow->Run();
}

int main( int argc, char **argv ) {
	Sys_InitTool();

	editorStart_t start;
	start.map = argc > 1 ? argv[1] : "";
	start.settings = { .data = DATA,
		.dataSource = "server",
		.project = PROJECT,
		.saving = EDIT_SAVE_BY_HAND,
		.author = "editor" };

	idKitDevice::Request( [start]( std::unique_ptr<idKitDevice> device,
							  const std::string                &error ) {
		if ( !device ) {
			fprintf( stderr, "WebGPU: %s\n", error.c_str() );
			Sys_ExitTool( EXIT_FAILURE );
		}
		Open( std::move( device ), start );
	} );
	emscripten_exit_with_live_runtime();
}

/*
==============================================================================

    What the page asks, and a test of it

==============================================================================
*/

extern "C" {

EMSCRIPTEN_KEEPALIVE const char *Editor_Tree() {
	static std::string json;
	json = pageWindow ? pageWindow->Ui().Tree().ToJson() : "";
	return json.c_str();
}

EMSCRIPTEN_KEEPALIVE int Editor_NumFrames() {
	return pageWindow ? pageWindow->NumFrames() : 0;
}

// the level that is open, `maps/game/room.map`
EMSCRIPTEN_KEEPALIVE const char *Editor_Map() {
	static std::string path;
	path = pageWindow ? pageWindow->Editor().MapPath() : "";
	return path.c_str();
}

EMSCRIPTEN_KEEPALIVE bool Editor_HasUnsaved() {
	return pageWindow && pageWindow->Editor().HasUnsaved();
}

// the page may be gone soon
EMSCRIPTEN_KEEPALIVE void Editor_KeepCopy() {
	if ( pageWindow ) {
		pageWindow->Editor().KeepCopy();
	}
}

} // extern "C"
