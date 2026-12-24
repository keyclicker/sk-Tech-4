// before idlib, which redefines functions of the C library as macros
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../../idlib/precompiled.h"

#include "../../sys/posix/posix_public.h"
#include "../../sys/sys_local.h"

#include "Golden.h"

static const char *gameName;

static char redirectBuffer[4096];

// not an idStr, their memory is gone when the program ends
static std::string captured;

/*
================
idGolden::Command
================
*/
void idGolden::Command( const char *text ) {
	cmdSystem->BufferCommandText( CMD_EXEC_NOW, text );
	cmdSystem->ExecuteCommandBuffer();
}

/*
================
idGolden::Frames
================
*/
void idGolden::Frames( int count ) {
	for ( int i = 0; i < count; i++ ) {
		common->Frame();
	}
}

/*
================
idGolden::Key
================
*/
void idGolden::Key( int key, bool down ) {
	Sys_AddKeyboardPoll( key, down );
}

/*
================
idGolden::CompileMap

Writes the .proc, .cm and .aas files into the save path
================
*/
void idGolden::CompileMap( const char *name ) {
	Command( va( "dmap maps/%s\n", name ) );
}

/*
================
idGolden::ChangeMap
================
*/
void idGolden::ChangeMap( const char *command ) {
	Command( command );

	// the web shows the loading screen for two frames, and loads then
	if ( !SYS_CAN_WAIT ) {
		idLib::frameNumber += 2;
		Command( "finishMapChange\n" );
	}
}

/*
================
idGolden::PlayMap
================
*/
void idGolden::PlayMap( const char *name ) {
	CompileMap( name );
	ChangeMap( va( "map %s\n", name ) );
	Frames( 1 );
}

/*
================
AppendRedirected
================
*/
static void AppendRedirected( const char *text ) {
	captured += text;
}

/*
================
idGolden::BeginLog
================
*/
void idGolden::BeginLog() {
	captured.clear();
	common->BeginRedirect(
		redirectBuffer, sizeof( redirectBuffer ), AppendRedirected );
}

/*
================
idGolden::EndLog
================
*/
idStr idGolden::EndLog() {
	common->EndRedirect();

	// the log of the test itself is better with it
	common->Printf( "%s", captured.c_str() );
	return captured.c_str();
}

/*
================
idGolden::WaitAfterError

  busy, a page can't sleep
================
*/
void idGolden::WaitAfterError() {
	const int start = Sys_Milliseconds();
	while ( Sys_Milliseconds() - start < 110 ) {}
}

/*
================
idGolden::ReadFile
================
*/
idStr idGolden::ReadFile( const char *name ) {
	void *buffer;

	if ( fileSystem->ReadFile( name, &buffer ) < 0 ) {
		return va( "no file %s\n", name );
	}

	const idStr text = static_cast<const char *>( buffer );
	fileSystem->FreeFile( buffer );
	return text;
}

/*
================
idGolden::GameState
================
*/
idStr idGolden::GameState() {
	Command( "dumpGameState state.txt\n" );
	return ReadFile( "state.txt" );
}

/*
================
idGolden::Game
================
*/
const char *idGolden::Game() {
	return gameName;
}

/*
================
FirstDifference

The first line that is not the same, with the entity or window it is about:
the last line before it that is not indented
================
*/
static idStr FirstDifference(
	const std::string &actual, const std::string &expected ) {
	std::istringstream actualLines( actual );
	std::istringstream expectedLines( expected );
	std::string        a, e, heading;

	for ( int line = 1;; line++ ) {
		const bool haveActual = !!std::getline( actualLines, a );
		const bool haveExpected = !!std::getline( expectedLines, e );

		if ( !haveActual && !haveExpected ) {
			return "";
		}

		if ( a != e || haveActual != haveExpected ) {
			return va( "line %d, after \"%s\":\n  actual   %s\n"
					   "  expected %s",
				line, heading.c_str(), haveActual ? a.c_str() : "<end>",
				haveExpected ? e.c_str() : "<end>" );
		}

		if ( !a.empty() && !isspace( static_cast<byte>( a[0] ) ) ) {
			heading = a;
		}
	}
}

/*
================
WithoutGlobals

A dump of the state without the checksum of the script's variables, which
lie in memory in steps of a pointer
================
*/
static std::string WithoutGlobals( const std::string &text ) {
	return text.substr( 0, text.find( "\nglobals " ) );
}

/*
================
idGolden::Compare
================
*/
void idGolden::Compare(
	const char *file, int line, const char *name, const idStr &actual ) {
	const std::string path = std::string( GOLDEN_EXPECTED "/" ) + name;

	if ( IS_64_BIT && getenv( "GOLDEN_UPDATE" ) ) {
		std::ofstream( path, std::ios::binary ) << actual.c_str();
		return;
	}

	std::stringstream expected;
	expected << std::ifstream( path, std::ios::binary ).rdbuf();

	if ( IS_64_BIT ) {
		CompareText( file, line, name, actual.c_str(), expected.str().c_str() );
	} else {
		CompareText( file, line, name, WithoutGlobals( actual.c_str() ).c_str(),
			WithoutGlobals( expected.str() ).c_str() );
	}
}

/*
================
idGolden::CompareText
================
*/
void idGolden::CompareText( const char *file, int line, const char *name,
	const char *actual, const char *expected ) {
	if ( idStr::Cmp( actual, expected ) ) {
		idTest::Fail( file, line,
			va( "%s, %s", name, FirstDifference( actual, expected ).c_str() ) );
	}
}

/*
================
main

<prefix of the tests> <base or d3xp>
================
*/
int main( int argc, char **argv ) {
	const char *prefix = argc > 1 ? argv[1] : "";
	gameName = argc > 2 ? argv[2] : "base";

	// what the last frame printed is what one needs after a crash
	setvbuf( stdout, nullptr, _IOLBF, 0 );

	// Every group of every build starts with an empty save path of its own, in
	// lower case or the file system complains. The next run finds and removes
	// what a crash left behind
	const std::string group =
		std::filesystem::absolute( argv[0] ).string() + " " + prefix + gameName;
	const std::string savePath = std::filesystem::temp_directory_path()
		/ va( "sktech4-golden-%016zx", std::hash<std::string>{}( group ) );
	std::filesystem::remove_all( savePath );

	const char *arguments[] = {
		"+set",
		"fs_basepath",
		GOLDEN_DATA,
		"+set",
		"fs_savepath",
		savePath.c_str(),
		"+set",
		"fs_game",
		idStr::Cmp( gameName, "base" ) ? gameName : "",
		"+set",
		"com_fixedStep",
		"1",
		"+set",
		"in_tty",
		"0",
	};

	Posix_EarlyInit();
	common->Init( std::size( arguments ), arguments, nullptr );
	Posix_LateInit();

	const int numFailed = idTest::Run( prefix );

	std::filesystem::remove_all( savePath );

	// printed last, after all the engine says about its shutdown
	Posix_SetExit( numFailed == 0 ? EXIT_SUCCESS : EXIT_FAILURE );
	common->Quit();
}
