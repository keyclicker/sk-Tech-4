// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "../sys/sys_process.h"
#include "EditSession.h"
#include "Operations.h"

/*
================
ProjectCreate
================
*/
static editResult_t<idJson> ProjectCreate(
	idEditSession &session, const idEditParms &parms ) {
	idEditProject project;

	project.folder =
		std::filesystem::absolute( parms.GetPath( "path" ) ).lexically_normal();
	if ( !project.folder.has_filename() ) {
		project.folder = project.folder.parent_path();
	}

	if ( parms.Has( "name" ) ) {
		project.name = parms.GetString( "name" );
	} else {
		// a name is engine text, a folder may be called anything
		const idJson folderName =
			idJson::FromUTF8( project.folder.filename().string() );
		if ( !folderName.GetText() ) {
			return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
				.message = "the name of the folder has characters that the "
						   "engine doesn't know",
				.hint = "give the project a `name`" } );
		}
		project.name = *folderName.GetText();
	}

	project.game = parms.GetString( "game" );
	project.startMap = parms.GetString( "startMap" );
	if ( parms.Has( "content" ) ) {
		project.content = parms.GetString( "content" );
	}

	return project.Create( session.IsDryRun() )
		.transform( [&]( const std::vector<editFileChange_t> &files ) {
			for ( const editFileChange_t &file : files ) {
				session.AddFile( file );
			}
			return project.ToJson();
		} );
}

/*
================
ProjectInfo
================
*/
static editResult_t<idJson> ProjectInfo(
	idEditSession &session, const idEditParms &parms ) {
	return session.GetProject().transform(
		[]( const idEditProject *project ) { return project->ToJson(); } );
}

/*
================
GameCommand

The command line that plays the project. What the person or the program adds
comes last and wins
================
*/
static std::vector<std::string> GameCommand( const idEditSession &session,
	const idEditProject &project, const editVariables_t &variables,
	const idEditParms &parms, const std::string &map ) {
	const char *program =
		parms.GetBool( "headless" ) ? "sktech4-headless" : "sktech4";
	std::vector<std::string> command = {
		( session.GetSettings().programs / program ).string(),
	};

	for ( const auto &[name, value] : variables ) {
		command.insert( command.end(), { "+set", name, value } );
	}
	command.insert( command.end(),
		{ "+set", "fs_savepath", project.SaveFolder().string() } );
	if ( !map.empty() ) {
		command.insert( command.end(), { "+map", map } );
	}
	command.append_range( parms.GetStrings( "arguments" ) );
	return command;
}

/*
================
ProjectRun

An exit code alone proves nothing: a map that ends in an error drops the
player to the menu, and the game goes on
================
*/
static editResult_t<idJson> ProjectRun(
	idEditSession &session, const idEditParms &parms ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}
	const auto variables = session.GetVariables();
	if ( !variables ) {
		return std::unexpected( variables.error() );
	}

	const std::string map =
		parms.Has( "map" ) ? parms.GetString( "map" ) : ( *project )->startMap;
	const std::vector<std::string> command =
		GameCommand( session, **project, *variables, parms, map );

	// a warning comes again in the summary after a load
	std::vector<std::string> warnings;
	std::string              error;

	const auto readLine = [&]( std::string_view line ) {
		constexpr std::string_view warningMark = "WARNING: ";
		constexpr std::string_view errorMarks[] = { "ERROR: ", "Sys_Error: " };

		common->Printf( "%.*s\n", (int)line.size(), line.data() );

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
		Sys_RunProcess( command, parms.GetNumber( "timeout" ), readLine );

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

/*
================
Project_AddOperations
================
*/
void Project_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "project.create",
		.help = "Make a project: a folder with a project.json and a folder "
				"for its content.",
		.parms = {
			{ .name = "path",
				.help = "the folder, which may exist already",
				.type = EDIT_PATH,
				.required = true,
				.positional = true },
			{ .name = "name",
				.help = "the name of the project, that of the folder if there "
						"is none" },
			{ .name = "game",
				.help = "the game that it builds on",
				.type = EDIT_ENUM,
				.defaultValue = BASE_GAMEDIR,
				.values = editGames },
			{ .name = "content",
				.help = "the folder for the content, made from the name if "
						"there is none" },
			{ .name = "startMap",
				.help = "the map to begin with, like `game/a`",
				.defaultValue = "" },
		},
		.changes = true,
		.writesFiles = true,
		.function = ProjectCreate,
	} );

	table.Add( {
		.name = "project.info",
		.help = "Show the project.",
		.function = ProjectInfo,
	} );

	table.Add( {
		.name = "project.run",
		.help = "Play the project and wait until the game ends. It fails if "
				"the game reports an error, too. Saves and configuration are "
				"in `.sk4/save` of the project.",
		.parms = {
			{ .name = "arguments",
				.help = "more arguments for the game, like `+wait 300 +quit`",
				.type = EDIT_LIST,
				.defaultValue = idJson::Array(),
				.positional = true },
			{ .name = "map",
				.help = "the map to begin with, `startMap` of the project if "
						"there is none, the menu if it is empty" },
			{ .name = "headless",
				.help = "without a window, sound and input",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "timeout",
				.help = "end the game after so many seconds, 0 is never",
				.type = EDIT_NUMBER,
				.defaultValue = 0 },
		},
		.function = ProjectRun,
	} );
}
