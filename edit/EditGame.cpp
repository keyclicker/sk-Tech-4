// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../sys/sys_process.h"
#include "EditGame.h"

/*
================
EditGame_Command
================
*/
editResult_t<std::vector<std::string>> EditGame_Command(
	idEditSession &session, const char *program ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}
	const auto variables = session.GetVariables();
	if ( !variables ) {
		return std::unexpected( variables.error() );
	}

	std::vector<std::string> command = {
		( session.GetSettings().programs / program ).string(),
	};
	for ( const auto &[name, value] : *variables ) {
		command.insert( command.end(), { "+set", name, value } );
	}
	command.insert( command.end(),
		{ "+set", "fs_savepath", ( *project )->SaveFolder().string() } );
	return command;
}

/*
================
EditGame_Run
================
*/
editResult_t<idJson> EditGame_Run( idEditSession &session,
	const std::vector<std::string> &command, double timeout,
	const editReadLine_t &readLine ) {
	// a warning comes again in the summary after a load
	std::vector<std::string> warnings;
	std::string              error;

	const auto readOutput = [&]( std::string_view line ) {
		constexpr std::string_view warningMark = "WARNING: ";
		constexpr std::string_view errorMarks[] = { "ERROR: ", "Sys_Error: " };

		common->Printf( "%.*s\n", (int)line.size(), line.data() );

		if ( readLine && readLine( line ) ) {
			return;
		}

		if ( line.starts_with( warningMark ) ) {
			line.remove_prefix( warningMark.size() );
			if ( !std::ranges::contains( warnings, line ) ) {
				warnings.emplace_back( line );
				session.AddWarning( line );
			}
			return;
		}

		// the menu waits for the player after this one
		if ( error.empty() && line.starts_with( "Can't find map " ) ) {
			error = line;
		}

		// the first one is the reason for the others
		for ( const std::string_view mark : errorMarks ) {
			if ( error.empty() && line.starts_with( mark ) ) {
				error = line.substr( mark.size() );
			}
		}
	};

	const sysProcessResult_t result =
		Sys_RunProcess( command, timeout, readOutput );

	switch ( result.end ) {
		case PROCESS_NOT_STARTED:
			return std::unexpected( editError_t{ .code = EDIT_FILE_ERROR,
				.message = "can't start the game: " + result.error,
				.file = command[0] } );

		case PROCESS_TIMED_OUT:
			return std::unexpected( editError_t{ .code = EDIT_TIMEOUT,
				.message = "the game was still running when the time was up",
				.hint = "`+quit` as the last argument ends it" } );

		case PROCESS_CRASHED:
			return std::unexpected( editError_t{ .code = EDIT_GAME_FAILED,
				.message = "the game crashed: " + result.error,
				.details = idJson::Object( { { "signal", result.code } } ) } );

		case PROCESS_EXITED: break;
	}

	idJson details = idJson::Object( { { "exitCode", result.code } } );
	if ( result.code || !error.empty() ) {
		editError_t failure = EditError_FromEngine( EDIT_GAME_FAILED,
			error.empty() ? "the game ended with an error" : error );
		failure.details = std::move( details );
		return std::unexpected( failure );
	}
	return details;
}
