// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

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

std::vector<editWarning_t> idEditSession::TakeEngineWarnings() {
	std::vector<editWarning_t> taken;

	for ( const std::string &warning : engine.TakeWarnings() ) {
		taken.push_back( EditWarning_FromEngine( warning ) );
	}
	return taken;
}

editResult_t<const idEditDecls *> idEditSession::Decls() {
	return decls.Refresh().transform(
		[&]() -> const idEditDecls * { return &decls; } );
}

/*
================
idEditSession::IsInProject
================
*/
bool idEditSession::IsInProject( const editOrigin_t &origin ) {
	const auto opened = GetProject();
	if ( !opened ) {
		return false;
	}

	const std::filesystem::path content =
		( *opened )->folder / ( *opened )->content / "";
	return std::filesystem::path( origin.path )
		.lexically_normal()
		.string()
		.starts_with( content.lexically_normal().string() );
}

/*
================
idEditSession::RunOperation
================
*/
editResult_t<idJson> idEditSession::RunOperation(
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
	return operation->changes ? RunChange( *operation, *checked )
							  : operation->function( *this, *checked );
}

void idEditSession::AddFile( editFileChange_t file ) {
	files.push_back( std::move( file ) );
}

/*
================
idEditSession::FilesToJson
================
*/
idJson idEditSession::FilesToJson(
	const std::vector<editFileChange_t> &list ) const {
	idJson json = idJson::Array();

	for ( const editFileChange_t &file : list ) {
		idJson entry = idJson::Object( {
			{ "path", idJson::FromUTF8( file.path ) },
			{ "file", idJson::FromUTF8( file.file.string() ) },
			{ "new", file.isNew },
		} );
		if ( IsDryRun() ) {
			entry.Set( "diff", idJson::FromUTF8( file.diff ) );
		}
		json.Append( std::move( entry ) );
	}
	return json;
}

/*
================
idEditSession::RunChange

An operation as a step of the history, which leaves nothing behind if it fails
================
*/
editResult_t<idJson> idEditSession::RunChange(
	const idEditOperation &operation, const idEditParms &parms ) {
	if ( operation.writesFiles && settings.saving == EDIT_SAVE_AT_END ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			std::string( operation.name )
				+ " writes files by itself, an atomic batch can't undo it" );
	}

	if ( !settings.project.empty() ) {
		const auto opened = GetProject();
		if ( !opened ) {
			return std::unexpected( opened.error() );
		}
		documents.SetContentFolder(
			( *opened )->folder / ( *opened )->content );
	}

	files.clear();
	const auto run = [&]() -> editResult_t<idJson> {
		idEditStep step( history, operation.name, settings.author );

		editResult_t<idJson> result = operation.function( *this, parms );
		if ( result ) {
			step.Commit();
		}
		return result;
	};

	// whatever ends the operation, an exception too
	struct cleanup_t {
		idEditDocuments &documents;

		~cleanup_t() {
			documents.DropCreated();
			documents.TakeChanges();
		}
	} cleanup{ documents };

	editResult_t<idJson> result = run();
	if ( !result ) {
		return result;
	}

	std::vector<editFileChange_t> changes = documents.TakeChanges();
	if ( settings.saving == EDIT_SAVE_EACH ) {
		if ( const auto saved = documents.Save(); !saved ) {
			documents.CloseChanged();
			return std::unexpected( saved.error() );
		}
	}
	if ( settings.saving == EDIT_SAVE_AT_END ) {
		unsaved.append_range( changes );
	}

	changes.append_range( std::exchange( files, {} ) );
	result->Set( "files", FilesToJson( changes ) );
	if ( IsDryRun() ) {
		result->Set( "dryRun", true );
	}
	return result;
}

/*
================
idEditSession::Answer

Call a function that gives a result, and turn whatever can happen in it into
an answer
================
*/
template<class function_t>
editAnswer_t idEditSession::Answer( const function_t &function ) {
	const auto run = [&]() -> editResult_t<idJson> {
		try {
			return function();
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

	warnings.append_range( TakeEngineWarnings() );
	answer.warnings = std::move( warnings );

	hasFailed |= !answer.result;
	return answer;
}

editAnswer_t idEditSession::Run( std::string_view name, const idJson &parms ) {
	return Answer( [&] { return RunOperation( name, parms ); } );
}

/*
================
idEditSession::Finish
================
*/
editAnswer_t idEditSession::Finish() {
	return Answer( [&]() -> editResult_t<idJson> {
		if ( hasFailed ) {
			return EditFail( EDIT_BATCH_FAILED,
				"an operation has failed, so nothing was written" );
		}
		if ( const auto saved = documents.Save(); !saved ) {
			return std::unexpected( saved.error() );
		}

		// a file once, though many operations have changed it
		std::vector<editFileChange_t> written;
		for ( editFileChange_t &change : std::exchange( unsaved, {} ) ) {
			if ( !std::ranges::contains(
					 written, change.path, &editFileChange_t::path ) ) {
				written.push_back( std::move( change ) );
			}
		}
		return idJson::Object( { { "files", FilesToJson( written ) } } );
	} );
}
