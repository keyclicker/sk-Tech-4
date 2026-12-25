// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGame.h"
#include "EditLiveGame.h"

namespace fs = std::filesystem;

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
	const auto set = [&]( const editVariables_t &list ) {
		for ( const auto &[name, value] : list ) {
			command.insert( command.end(), { "+set", name, value } );
		}
	};

	set( GameVariables( setup ) );
	if ( !setup.map.empty() ) {
		command.append_range( EditGame_MapArguments( setup.map ) );
	}

	// The last one of a name counts. They are set twice, before the engine
	// starts and in this order, as `map` turns `developer` off
	set( setup.variables );
	set( { { "fs_savepath", ( *folder / "save" ).string() } } );

	// no window and no sound, even on a desktop
	auto helper = idEditHelper::Start( {
		.name = "the game",
		.failure = EDIT_GAME_FAILED,
		.command = std::move( command ),
		.environment = { "SDL_VIDEO_DRIVER=offscreen",
			"SDL_AUDIO_DRIVER=dummy" },
		.log = *folder / "log.txt",
	} );
	if ( !helper ) {
		return std::unexpected( helper.error() );
	}
	game->helper = *std::move( helper );
	return game;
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

	auto answer = helper->Ask( request, setup.timeout, warnings );
	if ( answer || IsRunning() ) {
		return answer;
	}

	// what to do about a game that has ended
	editError_t failure = std::move( answer.error() );
	if ( failure.code == EDIT_TIMEOUT ) {
		failure.hint = "`timeout` of `game.start` gives it more";
	}
	if ( failure.message.starts_with( "Unable to initialize the " ) ) {
		failure.code = EDIT_NO_GPU;
		failure.hint = "a game with `draw` \"none\" needs no GPU";
	}
	return std::unexpected( std::move( failure ) );
}
