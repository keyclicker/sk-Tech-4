// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditSession.h"

/*
================
editAnswer_t::ToJson
================
*/
idJson editAnswer_t::ToJson() const {
	idJson json = idJson::Object( { { "ok", result.has_value() } } );

	if ( result ) {
		json.Set( "result", *result );
	} else {
		json.Set( "error", EditError_ToJson( result.error() ) );
	}

	idJson list = idJson::Array();
	for ( const editWarning_t &warning : warnings ) {
		list.Append( EditWarning_ToJson( warning ) );
	}
	json.Set( "warnings", std::move( list ) );
	return json;
}

idEditSession::idEditSession( const idEditOperationTable &table,
	idEditEngine &engine, editSettings_t settings )
	: table( table ), engine( engine ), settings( std::move( settings ) ) {}

/*
================
idEditSession::GetProject
================
*/
std::expected<const idEditProject *, editError_t> idEditSession::GetProject() {
	if ( settings.project.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_PROJECT,
			.message = "this folder is in no project",
			.hint = "--project names one, `sk4 project create <folder>` "
					"makes one" } );
	}

	if ( !project ) {
		std::expected<idEditProject, editError_t> opened =
			idEditProject::Open( settings.project );
		if ( !opened ) {
			return std::unexpected( opened.error() );
		}
		project = *std::move( opened );
	}
	return &*project;
}

/*
================
idEditSession::GetVariables
================
*/
std::expected<editVariables_t, editError_t> idEditSession::GetVariables() {
	const char *hint = "--data <folder>, SKTECH4_DATA or \"data\" in the "
					   "configuration of sk4 say where base/ or demo/ is";

	if ( settings.data.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_DATA,
			.message = "nobody said where the game data is",
			.hint = hint } );
	}
	if ( !EditData_IsValid( settings.data ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_DATA,
			.message = settings.data.string() + " (" + settings.dataSource
				+ ") has no " BASE_GAMEDIR "/ or " DEMO_GAMEDIR "/ in it",
			.hint = hint } );
	}

	// data alone will do, but a project that is broken is an error
	const idEditProject *opened = nullptr;
	if ( !settings.project.empty() ) {
		const auto found = GetProject();
		if ( !found ) {
			return std::unexpected( found.error() );
		}
		opened = *found;
	}
	return EditData_Variables( settings.data, opened );
}

void idEditSession::AddWarning( std::string_view text ) {
	warnings.push_back( EditWarning_FromEngine( text ) );
}

/*
================
idEditSession::RunOperation
================
*/
editResult_t idEditSession::RunOperation(
	std::string_view name, const idJson &parms ) {
	const idEditOperation *operation = table.Find( name );
	if ( !operation ) {
		return std::unexpected( editError_t{ .code = EDIT_UNKNOWN_OPERATION,
			.message = "there is no operation \"" + std::string( name ) + "\"",
			.hint = "`sk4 describe` lists them" } );
	}

	const auto checked = operation->Check( parms );
	if ( !checked ) {
		return std::unexpected( checked.error() );
	}

	if ( operation->needs != EDIT_NEEDS_NOTHING ) {
		const auto variables = GetVariables();
		if ( !variables ) {
			return std::unexpected( variables.error() );
		}

		const auto started = engine.Start( operation->needs, *variables );
		if ( !started ) {
			return std::unexpected( started.error() );
		}
	}
	return operation->function( *this, *checked );
}

/*
================
idEditSession::Run
================
*/
editAnswer_t idEditSession::Run( std::string_view name, const idJson &parms ) {
	const auto run = [&]() -> editResult_t {
		try {
			return RunOperation( name, parms );
		} catch ( const idEditFatalException &fatal ) {
			return std::unexpected(
				EditError_FromEngine( EDIT_ENGINE_BROKEN, fatal.error ) );
		} catch ( const idException &error ) {
			return std::unexpected(
				EditError_FromEngine( EDIT_ENGINE_ERROR, error.error ) );
		} catch ( const std::exception &error ) {
			return std::unexpected(
				editError_t{ EDIT_ENGINE_ERROR, error.what() } );
		}
	};

	warnings.clear();
	editAnswer_t answer = { run(), {} };

	for ( const std::string &warning : engine.TakeWarnings() ) {
		AddWarning( warning );
	}
	answer.warnings = std::move( warnings );
	return answer;
}
