// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditLiveGame.h"

namespace fs = std::filesystem;

// Seconds for a game that was told to quit, or to say where it hangs
constexpr double GAME_PATIENCE = 10.0;

/*
================
idEditLiveGame::TakeFolder

The first one that no other sk4 plays in, empty but for the last log
================
*/
editResult_t<fs::path> idEditLiveGame::TakeFolder( const fs::path &games ) {
	std::error_code error;

	for ( int number = 1; !error; number++ ) {
		fs::path folder = games / std::to_string( number );
		fs::create_directories( folder, error );

		// somebody has it, or nobody can
		lock = idSysLock::Take( ( folder / "lock" ).string() );
		if ( lock ) {
			fs::remove_all( folder / "save", error );
			return folder;
		}
		if ( !fs::exists( folder / "lock", error ) ) {
			break;
		}
	}
	return EditFail( EDIT_FILE_ERROR,
		"can't make a folder for the game in the project", games.string() );
}

/*
================
GameVariables

What the picture and the game depend on, whatever the machine is
================
*/
static editVariables_t GameVariables( const editLiveGame_t &setup ) {
	editVariables_t variables = {
		{ "com_remote", "1" },
		{ "com_machineSpec", "3" },
		{ "in_tty", "0" },
	};

	if ( setup.draw != GAME_DRAWS_NOTHING ) {
		variables.append_range( editVariables_t{
			{ "r_backend", setup.draw == GAME_DRAWS_GL ? "gl" : "webgpu" },
			{ "r_fullscreen", "0" },
			{ "r_mode", "-1" },
			{ "r_customWidth", std::to_string( setup.width ) },
			{ "r_customHeight", std::to_string( setup.height ) },
			{ "r_multiSamples", "0" },
			{ "image_anisotropy", "1" },
			{ "image_useCompression", "0" },
		} );
	}
	return variables;
}

const char *idEditLiveGame::Program( const editLiveGame_t &setup ) {
	return setup.draw == GAME_DRAWS_NOTHING ? "sktech4-headless" : "sktech4";
}

/*
================
idEditLiveGame::Start
================
*/
editResult_t<std::unique_ptr<idEditLiveGame>> idEditLiveGame::Start(
	const editLiveGame_t &setup, std::vector<std::string> command,
	const fs::path &games ) {
	std::unique_ptr<idEditLiveGame> game( new idEditLiveGame( setup ) );

	const auto folder = game->TakeFolder( games );
	if ( !folder ) {
		return std::unexpected( folder.error() );
	}
	game->log = *folder / "log.txt";

	const auto set = [&]( const editVariables_t &list ) {
		for ( const auto &[name, value] : list ) {
			command.insert( command.end(), { "+set", name, value } );
		}
	};

	set( GameVariables( setup ) );
	if ( !setup.map.empty() ) {
		command.insert( command.end(), { "+map", setup.map } );
	}

	// The last one of a name counts. They are set twice, before the engine
	// starts and in this order, as `map` turns `developer` off
	set( setup.variables );
	set( { { "fs_savepath", ( *folder / "save" ).string() } } );

	// no window and no sound, even on a desktop
	auto process = idSysProcess::Start( {
		.command = command,
		.environment = { "SDL_VIDEO_DRIVER=offscreen",
			"SDL_AUDIO_DRIVER=dummy" },
		.log = game->log.string(),
	} );
	if ( !process ) {
		return EditFail( EDIT_FILE_ERROR,
			"can't start the game: " + process.error(), command[0] );
	}
	game->process = *std::move( process );
	return game;
}

idEditLiveGame::~idEditLiveGame() {
	if ( process ) {
		process->Channel().Finish();
		process->Wait( GAME_PATIENCE );
	}
}

/*
================
idEditLiveGame::Lost

Why there won't be another answer. One that hangs is made to tell where
================
*/
editError_t idEditLiveGame::Lost( bool isHanging ) {
	if ( isHanging ) {
		process->Abort();
	}

	auto result = process->Wait( GAME_PATIENCE );
	process.reset();
	if ( isHanging || !result ) {
		result = { PROCESS_TIMED_OUT };
	}

	idEditGameOutput output;
	output.ReadFile( log );

	editError_t failure = output.Explain( *result ).value_or( editError_t{
		.code = EDIT_GAME_FAILED, .message = "the game has quit" } );
	if ( result->end == PROCESS_TIMED_OUT ) {
		failure.message = "the game gave no answer in "
			+ idJson( setup.timeout ).Write() + " seconds";
		failure.hint = "`timeout` of `game.start` gives it more";
	}
	if ( failure.message.starts_with( "Unable to initialize the " ) ) {
		failure.code = EDIT_NO_GPU;
		failure.hint = "a game with `draw` \"none\" needs no GPU";
	}

	if ( failure.details.IsNull() ) {
		failure.details = idJson::Object();
	}
	failure.details.Set( "log", idJson::FromUTF8( log.string() ) );
	return failure;
}

/*
================
idEditLiveGame::Ask
================
*/
editResult_t<idJson> idEditLiveGame::Ask( std::string_view operation,
	const idJson &parms, std::vector<std::string> &warnings ) {
	const idJson request = idJson::Object( {
		{ "operation", operation },
		{ "parameters", parms },
	} );

	std::string  line;
	channelEnd_t end = CHANNEL_CLOSED;
	if ( process->Channel().Send( request.Write() ) ) {
		end = process->Channel().Receive( line, setup.timeout );
	}
	if ( end != CHANNEL_LINE ) {
		return std::unexpected( Lost( end == CHANNEL_TIMED_OUT ) );
	}

	const auto answer = idJson::Parse( line );
	if ( !answer ) {
		return EditFail(
			EDIT_GAME_FAILED, "the answer of the game is no JSON" );
	}
	for ( const idJson &warning : answer->Find( "warnings" )->GetArray() ) {
		warnings.push_back( warning.Find( "message" )->GetText().value() );
	}
	if ( const idJson *error = answer->Find( "error" ) ) {
		return std::unexpected(
			EditError_FromJson( *error, EDIT_GAME_FAILED ) );
	}
	return *answer->Find( "result" );
}

/*
================
idEditLiveGame::Stop
================
*/
editResult_t<void> idEditLiveGame::Stop() {
	process->Channel().Finish();

	const auto result = process->Wait( GAME_PATIENCE );
	if ( !result || result->end != PROCESS_EXITED || result->code ) {
		return std::unexpected( Lost( !result ) );
	}
	process.reset();
	return {};
}
