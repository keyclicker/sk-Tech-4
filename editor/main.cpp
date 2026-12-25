// SPDX-License-Identifier: GPL-3.0-or-later
//
// The level editor, see docs/editor.md:
//
//   sktech4-editor [<map>]                    a window
//   sktech4-editor [<map>] --script <file>    no window, do what the file says
//   sktech4-editor <map> --measure            no window, how long things take
//
//   --data <folder>       the game, as for sk4
//   --project <folder>    where changes are saved, as for sk4
//   --verbose             what the engine prints
//
// A script has the commands of idKitRobot, and
//
//   picture <file.png>    tree <file.json>    wait <seconds>
//   size <width> <height>    scale <1.25>    theme <dark|light>
//   areas <x0.5(0,3)>    camera <x> <y> <z> <pitch> <yaw>
//   expect <path>    expect no <path>    expect <path> = <text>
//
// A path is as in idKitTree::Find, what is only text needs `label:` in front.
//
// `-` as its name is the standard input. An exit code of 77 is "no GPU".

#include "precompiled.h"

#include "../cli/Settings.h"
#include "../sys/sys_tool.h"
#include "../sys/sys_toolkit.h"
#include "../toolkit/webgpu/KitSurface.h"
#include "EditorScript.h"
#include "webgpu/EditorView.h"

/*
==============================================================================

    In a window

==============================================================================
*/

class idEditorWindow final : public idToolkitWindow::idClient {
public:
	idEditorWindow( std::unique_ptr<idToolkitWindow> newWindow,
		std::unique_ptr<idKitDevice> newDevice, const editorStart_t &start )
		: window( std::move( newWindow ) ),
		  device( std::move( newDevice ) ),
		  surface( *device, window->Native() ),
		  editor( *device, start.settings, start.isVerbose ),
		  view( *window, *device, surface.Format(), editor ) {
		editor.Start( start.map );
	}

	void Run() { window->Run( *this ); }

	void Event( kitEvent_t event ) override {
		view.Ui().Event( std::move( event ) );
	}
	void Frame() override;
	void Expose() override { exposed = true; }
	bool WantsToQuit() override { return editor.WantsToQuit(); }

	// it asks in the window
	bool Close() override {
		editor.Quit();
		view.Ui().Invalidate();
		return editor.WantsToQuit();
	}

	double NextWake() override {
		constexpr double SOON = 0.05;
		if ( editor.IsMoving() || editor.HasWork() ) {
			return window->Time();
		}
		return exposed ? window->Time() + SOON
					   : std::min( view.Ui().NextWake(), editor.NextRest() );
	}

private:
	std::unique_ptr<idToolkitWindow> window;
	std::unique_ptr<idKitDevice>     device;
	idKitSurface                     surface;
	idEditor                         editor;
	idEditorView                     view;
	bool                             exposed = true;
};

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

static int RunWindow( const editorStart_t &start ) {
	int result = EXIT_FAILURE;

	idKitDevice::Request(
		[&]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( !device ) {
				fprintf( stderr, "WebGPU: %s\n", error.c_str() );
				return;
			}
			std::unique_ptr<idToolkitWindow> window =
				idToolkitWindow::Open( "sk-Tech 4 editor", 1600, 1000 );
			if ( !window ) {
				return;
			}
			idEditorWindow editor(
				std::move( window ), std::move( device ), start );
			editor.Run();
			result = EXIT_SUCCESS;
		} );
	return result;
}

/*
==============================================================================

    The command line

==============================================================================
*/

static int Usage() {
	printf( "usage: sktech4-editor [<map>] [--script <file> | --measure]\n"
			"       [--data <folder>] [--project <folder>] [--verbose]\n" );
	return EXIT_FAILURE;
}

static int Run( std::span<char *> arguments ) {
	commandLine_t line;
	editorStart_t start;
	const char   *script = nullptr;
	bool          isMeasured = false;

	for ( size_t i = 0; i < arguments.size(); i++ ) {
		const std::string_view argument = arguments[i];
		const char            *next =
            i + 1 < arguments.size() ? arguments[i + 1] : nullptr;

		if ( argument == "--measure" ) {
			isMeasured = true;
		} else if ( argument == "--verbose" ) {
			start.isVerbose = true;
		} else if ( !argument.starts_with( "--" ) && start.map.empty() ) {
			start.map = argument;
		} else if ( next && argument == "--script" ) {
			script = arguments[++i];
		} else if ( next && argument == "--data" ) {
			line.data = arguments[++i];
		} else if ( next && argument == "--project" ) {
			line.project = arguments[++i];
		} else {
			return Usage();
		}
	}

	const auto settings = FindSettings( line );
	if ( !settings ) {
		fprintf( stderr, "%s\n", settings.error().message.c_str() );
		return EXIT_FAILURE;
	}
	start.settings = *settings;
	start.settings.author = "editor";
	start.settings.saving = EDIT_SAVE_BY_HAND;

	if ( script ) {
		return Editor_RunScript( start, script );
	}
	return isMeasured ? Editor_Measure( start ) : RunWindow( start );
}

int main( int argc, char **argv ) {
	Sys_InitTool();
	Sys_ExitTool( Run( { argv + 1, argv + argc } ) );
}
