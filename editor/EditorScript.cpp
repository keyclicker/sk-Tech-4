// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>

#include "../toolkit/KitRobot.h"
#include "EditorScript.h"
#include "webgpu/EditorView.h"

constexpr int NO_GPU = 77; // what ctest takes for skipped

// Nobody is there, and time passes only when it is told to
class idScriptPlatform final : public idKitPlatform {
public:
	double time = 0.0;

	double Time() override { return time; }
	void SetCursor( kitCursor_t ) override {}
	void SetTextInput( const kitRect_t * ) override {}
	void SetClipboard( std::string_view ) override {}
	void RequestPaste() override {}
};

/*
==============================================================================

    An editor that code uses

==============================================================================
*/

class idScriptEditor {
public:
	idScriptEditor( const idKitDevice &device, const editorStart_t &start )
		: device( device ),
		  editor( device, start.settings, start.isVerbose ),
		  view( platform, device, idKitPicture::FORMAT, editor ),
		  robot( view.Ui(), view.Program() ) {
		editor.Start( start.map );
	}

	idKitRobot::result_t Do( const std::string &line );

	// one frame, and all the work that it waits for
	void Update();
	// and draw it
	void Draw();
	// what sk4 does for the editor takes real time
	void FinishJob();
	void FinishAssets(); // all pictures that the browser wants
	// until the GPU has done it, too
	void Finish() { EditorDrawing_Finish( device ); }

	idEditor &Editor() { return editor; }
	idKit &Ui() { return view.Ui(); }
	idKitRobot &Robot() { return robot; }
	void SetSize( int newWidth, int newHeight ) {
		width = newWidth;
		height = newHeight;
	}
	void Wait( double seconds );

private:
	const idKitDevice            &device;
	idScriptPlatform              platform;
	idEditor                      editor;
	idEditorView                  view;
	idKitRobot                    robot;
	std::unique_ptr<idKitPicture> picture;
	int                           width = 1280;
	int                           height = 800;
	float                         scale = 1.0f;

	idKitRobot::result_t WritePicture( const std::string &path );
	idKitRobot::result_t WriteTree( const std::string &path );
	idKitRobot::result_t Expect( std::istream &words ) const;
	bool SetCamera( std::istream &words );
};

void idScriptEditor::Update() {
	if ( editor.Rest( platform.time ) ) {
		view.Ui().Invalidate();
	}
	view.SetView( width, height, scale );
	view.Update();
	while ( editor.HasWork() ) {
		editor.DoWork();
		view.Ui().Invalidate();
		view.Update();
	}
}

void idScriptEditor::Draw() {
	Update();
	view.Prepare();
	if ( !picture || picture->Width() != width
		|| picture->Height() != height ) {
		picture = std::make_unique<idKitPicture>( device, width, height );
	}
	picture->Draw( [&]( auto pass ) { view.Draw( pass ); } );
}

// as many frames as there would be
void idScriptEditor::Wait( double seconds ) {
	constexpr double FRAME = 1.0 / 60.0;
	const double     end = platform.time + seconds;

	while ( platform.time < end ) {
		platform.time = std::min( platform.time + FRAME, end );
		Update();
	}
}

void idScriptEditor::FinishJob() {
	Update();
	while ( editor.HasJob() ) {
		std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
		Wait( 0.2 );
	}
}

void idScriptEditor::FinishAssets() {
	Draw();
	while ( editor.HasAssetWork() ) {
		Draw();
	}
}

idKitRobot::result_t idScriptEditor::WritePicture( const std::string &path ) {
	Draw();
	if ( !picture->WritePng( path ) ) {
		return std::unexpected( "can't write " + path );
	}
	return {};
}

idKitRobot::result_t idScriptEditor::WriteTree( const std::string &path ) {
	std::ofstream file( path );
	file << view.Ui().Tree().ToJson() << '\n';
	if ( !file.flush() ) {
		return std::unexpected( "can't write " + path );
	}
	return {};
}

/*
================
idScriptEditor::Expect

`expect <path>`, `expect no <path>` or `expect <path> = <text>`, what a widget
says or the value that it has
================
*/
idKitRobot::result_t idScriptEditor::Expect( std::istream &words ) const {
	constexpr std::string_view NO = "no ";
	constexpr std::string_view EQUALS = " = ";

	std::string line;
	std::getline( words >> std::ws, line );
	std::string_view path = line;

	const bool isUnwanted = path.starts_with( NO );
	if ( isUnwanted ) {
		path.remove_prefix( NO.size() );
	}
	std::optional<std::string_view> wanted;
	if ( const size_t equals = path.find( EQUALS );
		equals != std::string_view::npos ) {
		wanted = path.substr( equals + EQUALS.size() );
		path = path.substr( 0, equals );
	}

	const kitNode_t *node = robot.Find( path );
	if ( isUnwanted ) {
		return node ? idKitRobot::result_t(
						  std::unexpected( "there is " + std::string( path ) ) )
					: idKitRobot::result_t();
	}
	if ( !node ) {
		return std::unexpected( "there is no " + std::string( path ) );
	}
	if ( !wanted || node->text == *wanted || node->value == *wanted ) {
		return {};
	}
	return std::unexpected( std::string( path ) + " is \""
		+ std::string( node->value.empty() ? node->text : node->value )
		+ "\"" );
}

// `camera <x> <y> <z> <pitch> <yaw>`
bool idScriptEditor::SetCamera( std::istream &words ) {
	idEditorViewport *viewport = editor.Viewport( editorViewKind_t::CAMERA );
	idVec3            origin;
	idAngles          angles = ang_zero;

	if ( !viewport
		|| !( words >> origin.x >> origin.y >> origin.z >> angles.pitch
			>> angles.yaw ) ) {
		return false;
	}
	viewport->camera.SetOrigin( origin );
	viewport->camera.SetAngles( angles );
	return true;
}

idKitRobot::result_t idScriptEditor::Do( const std::string &line ) {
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
	} else if ( command == "expect" ) {
		return Expect( words );
	} else if ( command == "size" ) {
		good = words >> width >> height && width > 0 && height > 0;
	} else if ( command == "scale" ) {
		good = words >> scale && scale > 0.0f;
	} else if ( command == "wait" ) {
		double seconds = 0.0;
		good = !!( words >> seconds );
		Wait( seconds );
	} else if ( command == "finish" ) {
		FinishJob();
		FinishAssets();
	} else if ( command == "theme" ) {
		std::string name;
		words >> name;
		good = name == "dark" || name == "light";
		editor.SetTheme( name == "light" );
	} else if ( command == "camera" ) {
		good = SetCamera( words );
	} else if ( command == "areas" ) {
		std::string text;
		words >> text;
		std::expected<idKitAreas, std::string> areas =
			idKitAreas::FromText( text );
		if ( !areas ) {
			return std::unexpected( areas.error() );
		}
		editor.SetAreas( std::move( *areas ) );
	} else {
		const idKitRobot::result_t done = robot.Do( line );
		if ( done ) {
			Draw(); // the next one may look for what is only there then
		}
		return done;
	}

	view.Ui().Invalidate();
	if ( !good ) {
		return std::unexpected( "can't understand \"" + line + "\"" );
	}
	return {};
}

/*
==============================================================================

    Modes

==============================================================================
*/

// The function gets an editor, and its result is the exit code
static int WithEditor( const editorStart_t             &start,
	const std::function<int( idScriptEditor &editor )> &function ) {
	int result = NO_GPU;

	idKitDevice::Request(
		[&]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( !device ) {
				fprintf( stderr, "no GPU: %s\n", error.c_str() );
				return;
			}
			{
				idScriptEditor editor( *device, start );
				editor.Update();
				if ( editor.Editor().HasFailed() ) {
					fprintf( stderr, "%s\n", editor.Editor().Status().c_str() );
					result = EXIT_FAILURE;
				} else {
					result = function( editor );
				}
			}
			if ( !device->Error().empty() ) {
				fprintf( stderr, "WebGPU: %s\n", device->Error().c_str() );
				result = EXIT_FAILURE;
			}
		} );
	return result;
}

int Editor_RunScript( const editorStart_t &start, const char *path ) {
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

	return WithEditor( start, [&]( idScriptEditor &editor ) {
		std::string line;

		for ( int number = 1; std::getline( lines, line ); number++ ) {
			if ( line.empty() || line[0] == '#' ) {
				continue;
			}
			if ( const idKitRobot::result_t done = editor.Do( line ); !done ) {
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

    Measurements, for the goals in docs/editor.md

==============================================================================
*/

using clock_type = std::chrono::steady_clock;

static double MillisecondsSince( clock_type::time_point start ) {
	return std::chrono::duration<double, std::milli>(
		clock_type::now() - start )
		.count();
}

static void PrintTimes( const char *name, std::vector<double> times ) {
	std::ranges::sort( times );
	fflush( stdout );
	printf( "%-28s median %8.3f  95%% %8.3f  worst %8.3f\n", name,
		times[times.size() / 2], times[times.size() * 95 / 100], times.back() );
}

// Through all pictures of the asset browser, as fast as a wheel goes
static void MeasureAssets( idScriptEditor &script ) {
	constexpr int   NUM_FRAMES = 300;
	constexpr float LINES = 6.0f; // of the wheel, between two frames

	std::vector<double> times;
	for ( int i = 0; i < NUM_FRAMES; i++ ) {
		if ( !script.Robot().Scroll( "Assets > Assets", LINES ) ) {
			return;
		}
		const auto frame = clock_type::now();
		script.Draw();
		script.Finish();
		times.push_back( MillisecondsSince( frame ) );
	}
	PrintTimes( "looking through assets", std::move( times ) );
}

int Editor_Measure( const editorStart_t &start ) {
	constexpr int NUM_FRAMES = 100;

	const auto began = clock_type::now();
	return WithEditor( start, [&]( idScriptEditor &script ) {
		idEditor &editor = script.Editor();
		if ( !editor.Level().IsOpen() ) {
			fprintf( stderr, "name a map to measure\n" );
			return EXIT_FAILURE;
		}

		// one camera as large as the window
		script.SetSize( 1920, 1080 );
		editor.SetAreas( idKitAreas( idEditor::CAMERA ) );
		script.Draw();
		script.Finish();
		printf( "%-28s        %7.0f\n", "start to picture",
			MillisecondsSince( began ) );

		const auto fly = [&]( const char *name, editorShading_t shading ) {
			idEditorViewport &viewport =
				*editor.Viewport( editorViewKind_t::CAMERA );
			viewport.shading = shading;
			editor.Level().Enter( viewport.camera );

			std::vector<double> times;
			for ( int i = 0; i < NUM_FRAMES; i++ ) {
				viewport.camera.Look( { 24.0f, 0.0f } );
				viewport.camera.Fly( idVec3( 4.0f, 0.0f, 0.0f ) );
				const auto frame = clock_type::now();
				script.Draw();
				script.Finish();
				times.push_back( MillisecondsSince( frame ) );
			}
			PrintTimes( name, std::move( times ) );
		};
		fly( "flying, evenly lit", editorShading_t::EVEN );
		fly( "flying, lit, first time", editorShading_t::LIT );
		fly( "flying, lit", editorShading_t::LIT );
		fly( "flying, wireframe", editorShading_t::WIRE );

		editor.ResetAreas();
		script.Draw();
		std::vector<double> times;
		for ( int i = 0; i < NUM_FRAMES; i++ ) {
			script.Ui().Invalidate();
			const auto frame = clock_type::now();
			script.Update();
			times.push_back( MillisecondsSince( frame ) );
		}
		PrintTimes( "describing the window", std::move( times ) );

		// from the mouse to the picture, in all views
		const auto need = []( const idKitRobot::result_t &done ) {
			if ( !done ) {
				fprintf( stderr, "%s\n", done.error().c_str() );
			}
		};
		idKitRobot &robot = script.Robot();
		const auto  drag = [&]( const char *name, editorItem_t item ) {
            editor.Select( { item } );
            script.Draw();
            need( robot.Hover( "Top > Top @ 0.5 0.5" ) );
            need( robot.Key( "G" ) );

            std::vector<double> times;
            for ( int i = 0; i < NUM_FRAMES; i++ ) {
                const std::string place =
                    va( "Top > Top @ %f 0.6", 0.2 + 0.6 * i / NUM_FRAMES );

                const auto frame = clock_type::now();
                need( robot.Hover( place ) );
                script.Draw();
                script.Finish();
                times.push_back( MillisecondsSince( frame ) );
            }
            need( robot.Key( "escape" ) );
            PrintTimes( name, std::move( times ) );
		};
		const idEditMap   &map = editor.Level().Map();
		const editorItem_t brush = { map.IdOf( 0 ),
			map.NumPrimitives( 0 ) / 2 };
		for ( int i = 1; i < map.NumEntities(); i++ ) {
			if ( map.ClassName( i ) == "light" ) {
				drag( "dragging a light", { map.IdOf( i ) } );
				break;
			}
		}
		drag( "dragging a brush", brush );

		// pictures of assets wait while a view is used
		editor.SetAreas( *idKitAreas::FromText( "y0.6(x0.5(0,1),8)" ) );
		script.Draw();
		MeasureAssets( script );
		drag( "dragging above assets", brush );
		const auto carry = [&]( const char *name ) {
			script.FinishAssets();
			need( robot.PressOn(
				"Assets > Assets @ 0.05 0.1", kitButton_t::LEFT ) );

			std::vector<double> times;
			for ( int i = 0; i < NUM_FRAMES; i++ ) {
				const std::string place = va(
					"Camera > Camera @ %f 0.7", 0.2 + 0.6 * i / NUM_FRAMES );

				const auto frame = clock_type::now();
				need( robot.MoveTo( place ) );
				script.Draw();
				script.Finish();
				times.push_back( MillisecondsSince( frame ) );
			}
			need( robot.Key( "escape" ) );
			need( robot.Release() );
			PrintTimes( name, std::move( times ) );
		};
		carry( "a material over brushes" );
		need( robot.Click( "Assets > Kind > Models" ) );
		carry( "a model over a floor" );

		need( robot.PressOn( "Camera > Camera", kitButton_t::RIGHT ) );
		fly( "flying above assets", editorShading_t::EVEN );
		need( robot.Release() );
		return EXIT_SUCCESS;
	} );
}
