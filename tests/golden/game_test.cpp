// before idlib, which redefines functions of the C library as macros
#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>

#include "../../idlib/precompiled.h"

#include "../../framework/KeyInput.h"
#include "../../game/Game.h"

#include "Golden.h"

/*
==============================================================================

    A running game: physics of boxes and a ragdoll, a mover, a monster on
    its way through the AAS, a player that walks and shoots

==============================================================================
*/

/*
================
ExpectedFile

base and d3xp are not the same game
================
*/
static const char *ExpectedFile( const char *name ) {
	return va( "%s-%s", idGolden::Game(), name );
}

/*
================
Hold
================
*/
static void Hold( int key, int frames ) {
	idGolden::Key( key, true );
	idGolden::Frames( frames );
	idGolden::Key( key, false );
}

TEST( game, simulation ) {
	idGolden::PlayMap( "rooms" );

	idGolden::Frames( 60 );
	CHECK_GOLDEN( ExpectedFile( "simulation-1.txt" ), idGolden::GameState() );

	idGolden::Frames( 240 );
	CHECK_GOLDEN( ExpectedFile( "simulation-2.txt" ), idGolden::GameState() );

	idGolden::Frames( 600 );
	CHECK_GOLDEN( ExpectedFile( "simulation-3.txt" ), idGolden::GameState() );
}

TEST( game, player ) {
	for ( const char *command : { "bind w _forward", "bind d _moveright",
			  "bind c _movedown", "bind SPACE _moveup", "bind LEFTARROW _left",
			  "bind CTRL _attack" } ) {
		idGolden::Command( command );
	}
	idGolden::PlayMap( "rooms" );

	Hold( 'w', 60 );
	Hold( K_LEFTARROW, 20 );
	Hold( K_SPACE, 30 );
	Hold( 'c', 30 );
	Hold( 'd', 20 );
	CHECK_GOLDEN( ExpectedFile( "player-1.txt" ), idGolden::GameState() );

	Hold( K_CTRL, 150 );
	CHECK_GOLDEN( ExpectedFile( "player-2.txt" ), idGolden::GameState() );
}

TEST( game, saveAndLoad ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Frames( 200 );

	idGolden::Command( "saveGame test\n" );
	const idStr saved = idGolden::GameState();
	idGolden::Frames( 200 );
	const idStr played = idGolden::GameState();

	idGolden::ChangeMap( "loadGame test\n" );
	const idStr loaded = idGolden::GameState();
	idGolden::Frames( 200 );
	const idStr playedAgain = idGolden::GameState();

	CHECK_GOLDEN( ExpectedFile( "saved.txt" ), saved );
	CHECK_GOLDEN( ExpectedFile( "played.txt" ), played );

	// the loaded game goes on like the one that was saved
	CHECK_SAME_TEXT( loaded, saved );
	CHECK_SAME_TEXT( playedAgain, played );
}

/*
================
idSaveRecorder

A save as text, a line for every value the game writes. The name of an
entity is not indented, so that a difference says whose value it is.
================
*/
class idSaveRecorder : public idFile {
public:
	int Write( const void *buffer, int len ) override;

	int WriteInt( const int value ) override;
	int WriteFloat( const float value ) override;
	int WriteBool( const bool value ) override;
	int WriteVec2( const idVec2 &vec ) override;
	int WriteVec3( const idVec3 &vec ) override;
	int WriteVec4( const idVec4 &vec ) override;
	int WriteVec6( const idVec6 &vec ) override;
	int WriteMat3( const idMat3 &mat ) override;

	const char *GetText() const { return text.c_str(); }

private:
	int WriteFloats( const float *values, int count );

	// not an idStr, it grows to megabytes
	std::string text;
	bool        isNameNext = false;
};

/*
================
idSaveRecorder::Write

Strings, and structures that go into a file as they are
================
*/
int idSaveRecorder::Write( const void *buffer, int len ) {
	const std::string_view bytes( static_cast<const char *>( buffer ), len );

	const bool isText = std::all_of( bytes.begin(), bytes.end(),
		[]( char c ) { return idStr::CharIsPrintable( c ) || c == '\n'; } );

	if ( isText ) {
		text += isNameNext ? "" : "\t";
		text += '"';
		text += bytes;
		text += "\"\n";
	} else {
		text += "\tbytes";
		for ( const char c : bytes ) {
			text += va( " %02x", static_cast<byte>( c ) );
		}
		text += '\n';
	}

	isNameNext = bytes == "name";
	return len;
}

/*
================
idSaveRecorder::WriteInt
================
*/
int idSaveRecorder::WriteInt( const int value ) {
	text += va( "\tint %d\n", value );
	return sizeof( value );
}

/*
================
idSaveRecorder::WriteBool
================
*/
int idSaveRecorder::WriteBool( const bool value ) {
	text += va( "\tbool %d\n", value );
	return sizeof( value );
}

/*
================
idSaveRecorder::WriteFloats
================
*/
int idSaveRecorder::WriteFloats( const float *values, int count ) {
	text += "\tfloats";
	for ( int i = 0; i < count; i++ ) {
		text += va( " %.9g", values[i] );
	}
	text += '\n';
	return count * sizeof( float );
}

int idSaveRecorder::WriteFloat( const float value ) {
	return WriteFloats( &value, 1 );
}

int idSaveRecorder::WriteVec2( const idVec2 &vec ) {
	return WriteFloats( vec.ToFloatPtr(), 2 );
}

int idSaveRecorder::WriteVec3( const idVec3 &vec ) {
	return WriteFloats( vec.ToFloatPtr(), 3 );
}

int idSaveRecorder::WriteVec4( const idVec4 &vec ) {
	return WriteFloats( vec.ToFloatPtr(), 4 );
}

int idSaveRecorder::WriteVec6( const idVec6 &vec ) {
	return WriteFloats( vec.ToFloatPtr(), 6 );
}

int idSaveRecorder::WriteMat3( const idMat3 &mat ) {
	return WriteFloats( mat.ToFloatPtr(), 9 );
}

/*
================
RecordSave
================
*/
static idStr RecordSave() {
	idSaveRecorder recorder;

	game->SaveGame( &recorder );
	return recorder.GetText();
}

/*
================
SettleFlags

Loading sets a few flags of its own accord, to update something that is
cached. Give `loaded` the flags of `saved` and return a line for each, with
the entity it is in.
================
*/
static idStr SettleFlags( idStr &loaded, const idStr &saved ) {
	std::istringstream before( saved.c_str() );
	std::istringstream after( loaded.c_str() );

	std::string settled;
	std::string changed;
	std::string entity;
	std::string was;
	std::string is;

	while ( std::getline( before, was ) && std::getline( after, is ) ) {
		if ( !was.empty() && was[0] != '\t' ) {
			entity = was;
		}
		if ( was != is && was.starts_with( "\tbool" )
			&& is.starts_with( "\tbool" ) ) {
			changed += entity + is + '\n';
			is = was;
		}
		settled += is + '\n';
	}

	loaded = settled.c_str();
	return changed.c_str();
}

/*
================
PlayClasses

An entity of every class that can stand alone, all of them at work
================
*/
static void PlayClasses() {
	idGolden::PlayMap( "classes" );
	idGolden::Command( "god" );

	// the base game takes the picture of an objective again after a load
	if ( !idStr::Cmp( idGolden::Game(), "base" ) ) {
		idGolden::Command( "remove objective" );
	}

	idGolden::Frames( 60 );
}

/*
================
PlayOn

What the entities do from here on. Not the ragdolls, a load changes their
friction: docs/known-bugs.md
================
*/
static idStr PlayOn() {
	for ( const char *ragdoll :
		{ "ragdoll", "afentity_withattachedhead", "afentity_steampipe" } ) {
		idGolden::Command( va( "remove %s", ragdoll ) );
	}
	idGolden::Frames( 60 );

	// an entity out of sight waits to be presented, until a load does it
	std::string       state = idGolden::GameState().c_str();
	const std::string key = " think 0x";
	for ( size_t at = state.find( key ); at != std::string::npos;
		at = state.find( key, at + 1 ) ) {
		const size_t start = at + key.size();
		const size_t end = state.find( ' ', start );
		const int    flags =
			std::stoi( state.substr( start, end - start ), nullptr, 16 );
		state.replace( start, end - start, va( "%x", flags & ~8 ) );
	}
	return state.c_str();
}

/*
================
game.classes

What a class forgets to save is not the same in a second save, or it goes on
differently
================
*/
TEST( game, classes ) {
	PlayClasses();
	idGolden::Command( "saveGame test\n" );
	const idStr saved = RecordSave();

	idGolden::ChangeMap( "loadGame test\n" );
	idStr savedAgain = RecordSave();

	CHECK_GOLDEN(
		ExpectedFile( "classes-flags.txt" ), SettleFlags( savedAgain, saved ) );
	CHECK_SAME_TEXT( savedAgain, saved );

	const idStr loaded = PlayOn();
	PlayClasses();
	CHECK_SAME_TEXT( loaded, PlayOn() );
}

/*
================
game.vehicle

A vehicle has pointers into its ragdoll, which a load has to find again
================
*/
TEST( game, vehicle ) {
	idGolden::PlayMap( "classes" );
	idGolden::Command( "god" );
	idGolden::Command( "spawn class_afentity_vehiclefourwheels\n" );
	idGolden::Frames( 30 );

	idGolden::Command( "saveGame test\n" );
	idGolden::ChangeMap( "loadGame test\n" );
	idGolden::Frames( 30 );

	CHECK( idGolden::GameState().Find( "idAFEntity_VehicleFourWheels" ) >= 0 );
}

/*
================
CanDamage

If a moveable hurts what it hits. A save is the only one to tell: it is the
fourth bool after the name of the damage.
================
*/
static bool CanDamage( const char *moveable ) {
	const std::string save = RecordSave().c_str();

	// its spawn arguments have the name of the damage too
	const std::string name = va( "\n\"%s\"\n", moveable );
	size_t            at = save.find( name );
	CHECK( at != std::string::npos );
	at = save.rfind( "\"damage_test\"", save.find( "\n\"", at + name.size() ) );
	CHECK( at != std::string::npos );

	const std::string key = "\tbool ";
	for ( int i = 0; i < 4; i++ ) {
		at = save.find( key, at ) + key.size();
	}
	return save[at] == '1';
}

/*
================
game.thrownObject

What hurts only when it is thrown stops hurting after a while. In the base game
it never does, id fixed that in the expansion.
================
*/
TEST( game, thrownObject ) {
	idGolden::PlayMap( "rooms" );
	idGolden::Command( "god" );
	idGolden::Command( "spawn class_moveable name thrown model box_1"
					   " origin \"-128 48 48\" def_damage damage_test"
					   " damageWhenActive 1\n" );
	idGolden::Command( "spawn class_phantomobjects name ghosts"
					   " target0 thrown end_time 0.55\n" );
	idGolden::Frames( 5 );
	CHECK( !CanDamage( "thrown" ) );

	idGolden::Command( "trigger ghosts\n" );
	for ( int i = 0; i < 180 && !CanDamage( "thrown" ); i++ ) {
		idGolden::Frames( 1 );
	}
	CHECK( CanDamage( "thrown" ) );

	// it lasts 2.5 seconds
	idGolden::Frames( 120 );
	CHECK( CanDamage( "thrown" ) );
	idGolden::Frames( 60 );
	CHECK_EQ(
		CanDamage( "thrown" ), idStr::Cmp( idGolden::Game(), "d3xp" ) != 0 );
}

/*
================
game.noWeapon

A player whose definition has no weapon at all
================
*/
TEST( game, noWeapon ) {
	idDecl *player = const_cast<idDecl *>(
		declManager->FindType( DECL_ENTITYDEF, "player_doommarine", false ) );
	CHECK( player );

	idStr text;
	text.Fill( ' ', player->GetTextLength() );
	player->GetText( &text[0] );

	idStr unarmed = text;
	unarmed.Replace( "\"weapon\"", "\"no_weapon\"" );
	unarmed.Replace( "\"def_weapon0\"", "\"no_weapon0\"" );
	CHECK( unarmed != text );

	player->SetText( unarmed );
	player->Invalidate();
	idGolden::PlayMap( "rooms" );
	Hold( K_CTRL, 30 );
	CHECK( idGolden::GameState().Find( "idPlayer" ) >= 0 );

	player->SetText( text );
	player->Invalidate();
	idGolden::PlayMap( "rooms" );
}

/*
================
game.missingGui

The test data has no scoreboard for the flag games of the expansion
================
*/
TEST( game, missingGui ) {
	if ( idStr::Cmp( idGolden::Game(), "d3xp" ) ) {
		return;
	}

	idGolden::CompileMap( "rooms" );
	idGolden::Command( "set net_LANServer 1\n" );
	idGolden::Command( "set si_pure 0\n" );
	idGolden::Command( "set si_gameType CTF\n" );
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "spawnServer rooms\n" );

	idGolden::BeginLog();
	idGolden::Frames( 5 );
	const idStr log = idGolden::EndLog();
	CHECK( log.Find( "Couldn't load gui 'guis/ctfscoreboard.gui'" ) >= 0 );

	idGolden::Command( "set si_gameType singleplayer\n" );
	idGolden::PlayMap( "rooms" );
}
