// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGame.h"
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
ProjectRun

What the person or the program adds comes last and wins
================
*/
static editResult_t<idJson> ProjectRun(
	idEditSession &session, const idEditParms &parms ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}

	auto command = EditGame_Command(
		session, parms.GetBool( "headless" ) ? "sktech4-headless" : "sktech4" );
	if ( !command ) {
		return std::unexpected( command.error() );
	}

	const std::string map =
		parms.Has( "map" ) ? parms.GetString( "map" ) : ( *project )->startMap;
	if ( !map.empty() ) {
		command->append_range( EditGame_MapArguments( map ) );
	}
	command->append_range( parms.GetStrings( "arguments" ) );

	return EditGame_Run( session, *command, parms.GetNumber( "timeout" ) );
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
