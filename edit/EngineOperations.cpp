// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditSession.h"
#include "Operations.h"

/*
================
EngineInfo

Tells what is wrong with the data or the project instead of failing: this is
where somebody looks who has a problem with them
================
*/
static editResult_t<idJson> EngineInfo(
	idEditSession &session, const idEditParms &parms ) {
	const editSettings_t &settings = session.GetSettings();

	idJson data = idJson::Object();
	if ( !settings.data.empty() ) {
		data.Set( "path", idJson::FromUTF8( settings.data.string() ) );
		data.Set( "from", settings.dataSource );
	}
	if ( const auto variables = session.GetVariables();
		!variables && variables.error().code == EDIT_NO_DATA ) {
		data.Set( "error", EditError_ToJson( variables.error() ) );
	}

	idJson project = idJson::Object();
	if ( const auto opened = session.GetProject() ) {
		project = ( *opened )->ToJson();
	} else if ( opened.error().code != EDIT_NO_PROJECT ) {
		project.Set( "error", EditError_ToJson( opened.error() ) );
	}

	return idJson::Object( {
		{ "version", cvarSystem->GetCVarString( "si_version" ) },
		{ "data", data },
		{ "project", project },
	} );
}

void Engine_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "engine.info",
		.help = "The version of the engine, and which game data and project "
				"are in use.",
		.function = EngineInfo,
	} );
}
