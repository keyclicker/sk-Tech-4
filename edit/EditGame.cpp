// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGame.h"
#include "EditGameOutput.h"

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

std::vector<std::string> EditGame_MapArguments( std::string_view map ) {
	constexpr std::string_view folder = "maps/";
	constexpr std::string_view extension = ".map";

	if ( map.starts_with( folder ) ) {
		map.remove_prefix( folder.size() );
	}
	if ( map.ends_with( extension ) ) {
		map.remove_suffix( extension.size() );
	}
	return { "+map", std::string( map ) };
}

/*
================
EditGame_Run
================
*/
editResult_t<idJson> EditGame_Run( idEditSession &session,
	const std::vector<std::string> &command, double timeout,
	const editReadLine_t &readLine ) {
	idEditGameOutput output;

	const sysProcessResult_t result =
		Sys_RunProcess( command, timeout, [&]( std::string_view line ) {
			common->Printf( "%.*s\n", (int)line.size(), line.data() );
			if ( !readLine || !readLine( line ) ) {
				output.ReadLine( line );
			}
		} );

	for ( const std::string &warning : output.Warnings() ) {
		session.AddWarning( warning );
	}

	if ( std::optional<editError_t> failure = output.Explain( result ) ) {
		if ( result.end == PROCESS_NOT_STARTED ) {
			failure->file = command[0];
		}
		if ( result.end == PROCESS_TIMED_OUT ) {
			failure->hint = "`+quit` as the last argument ends it";
		}
		return std::unexpected( *failure );
	}
	return idJson::Object( { { "exitCode", result.code } } );
}
