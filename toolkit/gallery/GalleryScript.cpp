// SPDX-License-Identifier: GPL-3.0-or-later

#include "GalleryScript.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>

#include "../KitRobot.h"
#include "GalleryView.h"

constexpr int NO_GPU = 77; // what ctest takes for skipped

// Nobody is there, and time passes only when it is told to
class idScriptPlatform final : public idKitPlatform {
public:
	double time = 0.0;

	explicit idScriptPlatform( std::function<void( kitEvent_t )> send = {} )
		: send( std::move( send ) ) {}

	double Time() override { return time; }
	void SetCursor( kitCursor_t ) override {}
	void SetTextInput( const kitRect_t * ) override {}
	void SetClipboard( std::string_view text ) override { clipboard = text; }
	void RequestPaste() override {
		send( { .type = kitEventType_t::PASTE, .text = clipboard } );
	}

private:
	std::string                       clipboard;
	std::function<void( kitEvent_t )> send;
};

/*
==============================================================================

    Scripts

==============================================================================
*/

class idGalleryScript {
public:
	explicit idGalleryScript( const idKitDevice &device )
		: device( device ),
		  platform( [this]( kitEvent_t event ) {
			  view.Ui().Event( std::move( event ) );
		  } ),
		  view( platform, device, idKitPicture::FORMAT ),
		  robot( view.Ui(), view.Program() ) {}

	idKitRobot::result_t Do( const std::string &line );

private:
	const idKitDevice &device;
	idScriptPlatform   platform;
	idGalleryView      view;
	idKitRobot         robot;

	int   width = 1280;
	int   height = 800;
	float scale = 1.0f;

	void Update() {
		view.SetView( width, height, scale );
		view.Update();
	}
	idKitRobot::result_t WritePicture( const std::string &path );
	idKitRobot::result_t WriteTree( const std::string &path );
};

idKitRobot::result_t idGalleryScript::WritePicture( const std::string &path ) {
	view.Prepare();
	idKitPicture picture( device, width, height );
	picture.Draw( [&]( WGPURenderPassEncoder pass ) { view.Draw( pass ); } );

	if ( !picture.WritePng( path ) ) {
		return std::unexpected( "can't write " + path );
	}
	return {};
}

idKitRobot::result_t idGalleryScript::WriteTree( const std::string &path ) {
	std::ofstream file( path );
	file << view.Ui().Tree().ToJson() << '\n';
	if ( !file.flush() ) {
		return std::unexpected( "can't write " + path );
	}
	return {};
}

idKitRobot::result_t idGalleryScript::Do( const std::string &line ) {
	std::istringstream words( line );
	std::string        command;
	words >> command;

	Update(); // whatever the last line has left to do
	bool good = true;

	if ( command == "picture" || command == "tree" ) {
		std::string path;
		good = !!( words >> path );
		if ( good ) {
			return command == "tree" ? WriteTree( path ) : WritePicture( path );
		}
	} else if ( command == "size" ) {
		good = words >> width >> height && width > 0 && height > 0;
	} else if ( command == "scale" ) {
		good = words >> scale && scale > 0.0f;
	} else if ( command == "wait" ) {
		double seconds = 0.0;
		good = !!( words >> seconds );
		platform.time += seconds;
	} else if ( command == "theme" ) {
		std::string name;
		words >> name;
		good = name == "dark" || name == "light";
		view.Gallery().SetTheme( name == "light" );
	} else if ( command == "page" ) {
		int page = 0;
		good = words >> page && page >= 0 && page <= idGallery::PAGE_DENSE;
		view.Gallery().SetPage( static_cast<idGallery::page_t>( page ) );
	} else if ( command == "areas" ) {
		std::string text;
		words >> text;
		std::expected<idKitAreas, std::string> areas =
			idKitAreas::FromText( text );
		if ( !areas ) {
			return std::unexpected( areas.error() );
		}
		view.Gallery().SetAreas( std::move( *areas ) );
	} else {
		return robot.Do( line );
	}

	view.Ui().Invalidate();
	if ( !good ) {
		return std::unexpected( "can't understand \"" + line + "\"" );
	}
	return {};
}

// The function gets a device, and its result is the exit code
static int WithDevice(
	const std::function<int( const idKitDevice &device )> &function ) {
	int result = NO_GPU;

	idKitDevice::Request(
		[&]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( !device ) {
				fprintf( stderr, "no GPU: %s\n", error.c_str() );
				return;
			}
			result = function( *device );
			if ( !device->Error().empty() ) {
				fprintf( stderr, "WebGPU: %s\n", device->Error().c_str() );
				result = EXIT_FAILURE;
			}
		} );
	return result;
}

int Gallery_RunScript( const char *path ) {
	const bool    isStandard = std::string_view( path ) == "-";
	std::ifstream file;
	if ( !isStandard ) {
		file.open( path );
		if ( !file ) {
			fprintf( stderr, "can't read %s\n", path );
			return EXIT_FAILURE;
		}
	}
	std::istream &lines = isStandard ? std::cin : file;

	return WithDevice( [&]( const idKitDevice &device ) {
		idGalleryScript script( device );
		std::string     line;

		for ( int number = 1; std::getline( lines, line ); number++ ) {
			if ( line.empty() || line[0] == '#' ) {
				continue;
			}
			if ( const idKitRobot::result_t done = script.Do( line ); !done ) {
				fprintf(
					stderr, "%s:%d: %s\n", path, number, done.error().c_str() );
				return EXIT_FAILURE;
			}
		}
		return EXIT_SUCCESS;
	} );
}

/*
==============================================================================

    Measurements

==============================================================================
*/

int Gallery_Measure() {
	constexpr int NUM_PICTURES = 300;
	constexpr int WIDTH = 2560;
	constexpr int HEIGHT = 1440;

	return WithDevice( [&]( const idKitDevice &device ) {
		idScriptPlatform platform;
		idKitFonts       fonts;
		idKitDrawList    list;
		idKitPainter     painter( fonts, list );
		idKitRenderer    renderer(
            device.Device(), device.Queue(), idKitPicture::FORMAT );
		idKit        ui( platform, fonts );
		idGallery    gallery;
		idKitPicture picture( device, WIDTH, HEIGHT );

		std::vector<double> times[3];
		const auto          measure = [&]( int step, const auto &function ) {
            const auto start = std::chrono::steady_clock::now();
            function();
            times[step].push_back( std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start )
							 .count() );
		};

		ui.SetView( WIDTH, HEIGHT, 1.0f );
		for ( int i = 0; i < NUM_PICTURES; i++ ) {
			ui.Invalidate();
			measure( 0, [&]() {
				ui.Frame( [&]( idKit &kit ) { gallery.DescribeDense( kit ); } );
			} );
			measure( 1,
				[&]() { painter.Paint( ui.Tree(), ui.Theme(), ui.Scale() ); } );
			measure( 2, [&]() {
				renderer.Prepare( list, fonts.Atlas(), WIDTH, HEIGHT );
				picture.Draw( [&]( WGPURenderPassEncoder pass ) {
					renderer.Draw( pass );
				} );
			} );
		}

		printf( "%d nodes, %zu quads, milliseconds of the CPU\n",
			ui.Tree().Num(), list.Quads().size() );
		constexpr const char *NAMES[] = { "describe, layout", "paint",
			"hand to the GPU" };
		for ( int step = 0; step < 3; step++ ) {
			std::vector<double> &all = times[step];
			const double         first = all.front();
			std::ranges::sort( all );
			printf( "%-18s median %.3f  95%% %.3f  first %.3f\n", NAMES[step],
				all[all.size() / 2], all[all.size() * 95 / 100], first );
		}
		return EXIT_SUCCESS;
	} );
}
