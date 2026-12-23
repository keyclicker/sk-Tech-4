#include <algorithm>
#include <chrono>
#include <span>
#include <thread>
#include <vector>

#include "../../idlib/precompiled.h"

#include "Golden.h"

/*
==============================================================================

    Loads saves that were changed after the game wrote them

==============================================================================
*/

using bytes_t = std::vector<byte>;

static constexpr const char *SAVE_FILE = "savegames/test.save";

/*
================
MakeSave
================
*/
static bytes_t MakeSave( const char *command = "" ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Command( command );
	idGolden::Frames( 30 );
	idGolden::Command( "saveGame test\n" );

	void     *buffer;
	const int size = fileSystem->ReadFile( SAVE_FILE, &buffer );

	const byte   *file = static_cast<byte *>( buffer );
	const bytes_t save( file, file + size );
	fileSystem->FreeFile( buffer );

	return save;
}

/*
================
GameHeader

Where the game's part of a save starts: a mark, the version, the build number,
the module as a string and the size of a pointer.
================
*/
static size_t GameHeader( const bytes_t &save ) {
	const char mark[] = { 'S', '4', 'S', 'V' };
	const auto found = std::search(
		save.begin(), save.end(), std::begin( mark ), std::end( mark ) );

	CHECK( found != save.end() );
	return found - save.begin();
}

/*
================
Load

Returns what the engine prints.
================
*/
static idStr Load( std::span<const byte> save ) {
	fileSystem->WriteFile( SAVE_FILE, save.data(), save.size() );

	// from inside of a frame, that is where errors are caught
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "loadGame test\n" );

	idGolden::BeginLog();
	idGolden::Frames( 5 );
	return idGolden::EndLog();
}

/*
================
CheckLevelRestarts

Says what is wrong with the save, and starts the level over.
================
*/
static void CheckLevelRestarts( const bytes_t &save, const char *reason ) {
	const idStr log = Load( save );

	CHECK( log.Find( reason ) >= 0 );
	CHECK( log.Find( "Game Map Init ---" ) >= 0 );
}

TEST( save, otherVersion ) {
	bytes_t save = MakeSave();

	save[GameHeader( save ) + 4]++;
	CheckLevelRestarts( save, "Save game has format version" );
}

TEST( save, olderVersion ) {
	bytes_t save = MakeSave();

	save[GameHeader( save ) + 4] = 1;
	CheckLevelRestarts( save, "Save game has format version 1" );
}

TEST( save, otherModule ) {
	bytes_t save = MakeSave();

	save[GameHeader( save ) + 16] = 'x';
	CheckLevelRestarts( save, "Save game was made by the game module" );
}

TEST( save, otherPointerSize ) {
	bytes_t save = MakeSave();

	save[GameHeader( save ) + 20] = 2;
	CheckLevelRestarts( save, "Save game was made by a 16-bit build" );
}

TEST( save, cutOff ) {
	bytes_t save = MakeSave();

	save.resize( save.size() / 2 );
	CheckLevelRestarts( save, "Save game is not complete" );
}

/*
================
WithoutHeader

The save as the game wrote it before it had the header and the mark at the end.
================
*/
static bytes_t WithoutHeader( bytes_t save ) {
	const auto    header = save.begin() + GameHeader( save );
	const bytes_t buildNumber( header + 8, header + 12 );

	save.resize( save.size() - 4 );
	save.erase( header, header + 24 );
	save.insert( header, buildNumber.begin(), buildNumber.end() );
	return save;
}

TEST( save, oldFormat ) {
	const bytes_t save = WithoutHeader( MakeSave() );
	const idStr   log = Load( save );

	CHECK( log.Find( "Game Map Init SaveGame" ) >= 0 );
	CHECK( log.Find( "Game Map Init ---" ) < 0 );
	CHECK( log.Find( "ERROR" ) < 0 );
}

// steam pipes save more than they did before the header
TEST( save, oldFormatOfClass ) {
	const bytes_t save = MakeSave( "spawn class_afentity_steampipe\n" );

	CheckLevelRestarts( WithoutHeader( save ),
		"Save game has a 'idAFEntity_SteamPipe' of an older format" );
}

// nothing tells that it is cut off until the game has read that far
TEST( save, oldFormatCutOff ) {
	const bytes_t save = WithoutHeader( MakeSave() );

	constexpr int STEPS = 12;
	for ( int i = 1; i < STEPS; i++ ) {
		// the engine quits after a few errors in a row
		std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );

		const idStr log =
			Load( std::span( save ).first( save.size() * i / STEPS ) );
		CHECK( log.Find( "ERROR: Save game" ) >= 0 );
	}

	// and the next map is not taken for the rest of it
	idGolden::PlayMap( "rooms" );
}

TEST( save, whileDead ) {
	// the box that says no is of the engine, no level may free it
	idGolden::PlayMap( "rooms" );
	idGolden::PlayMap( "rooms" );
	idGolden::Command( "kill\n" );
	idGolden::Frames( 10 );

	// it is open until the game behind it ends
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "wait 5; disconnect\n" );

	idGolden::BeginLog();
	idGolden::Command( "saveGame dead\n" );
	const idStr log = idGolden::EndLog();

	CHECK( log.Find( "You must be alive to save the game" ) >= 0 );
	CHECK( fileSystem->ReadFile( "savegames/dead.save", nullptr ) < 0 );
	idGolden::Frames( 10 );
}
