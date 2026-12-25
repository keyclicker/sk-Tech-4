// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditGame.h"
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
		documents.SetContentFolder( project->folder / project->content );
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
idEditSession::CheckSaved

Another program reads files, and would not see what is only in documents
================
*/
editResult_t<void> idEditSession::CheckSaved( const char *who ) const {
	if ( documents.ChangedPaths().empty() ) {
		return {};
	}
	return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
		.message = std::string( "there are changes that no file has yet, " )
			+ who + " would not see them",
		.hint = "a batch without --atomic and --dry-run writes each of "
				"them" } );
}

/*
================
idEditSession::StartGame
================
*/
editResult_t<idEditLiveGame *> idEditSession::StartGame(
	const editLiveGame_t &setup ) {
	if ( game ) {
		return std::unexpected( editError_t{ .code = EDIT_ALREADY_EXISTS,
			.message = "a game runs already",
			.hint = "`game.stop` ends it" } );
	}
	if ( const auto saved = CheckSaved( "the game" ); !saved ) {
		return std::unexpected( saved.error() );
	}

	const auto project = GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}
	auto command = EditGame_Command( *this, idEditLiveGame::Program( setup ) );
	if ( !command ) {
		return std::unexpected( command.error() );
	}

	return idEditLiveGame::Start( setup, *std::move( command ),
		( *project )->folder / idEditProject::LOCAL_FOLDER / "games" )
		.transform( [&]( std::unique_ptr<idEditLiveGame> started ) {
			game = std::move( started );
			return game.get();
		} );
}

/*
================
idEditSession::Game
================
*/
editResult_t<idEditLiveGame *> idEditSession::Game() {
	if ( !game ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_GAME,
			.message = "no game runs",
			.hint = "`game.start` starts one for the lines of a `sk4 batch` "
					"that come after it" } );
	}
	return game.get();
}

/*
================
idEditSession::AskGame

After an answer that was the last one there is no game
================
*/
editResult_t<idJson> idEditSession::AskGame(
	std::string_view operation, const idJson &parms ) {
	const auto running = Game();
	if ( !running ) {
		return std::unexpected( running.error() );
	}

	std::vector<std::string> said;
	editResult_t<idJson> result = ( *running )->Ask( operation, parms, said );
	for ( const std::string &warning : said ) {
		AddWarning( warning );
	}
	if ( !( *running )->IsRunning() ) {
		game.reset();
	}
	return result;
}

editResult_t<void> idEditSession::StopGame() {
	return Game().and_then( [&]( idEditLiveGame * ) {
		const std::unique_ptr<idEditLiveGame> last = std::move( game );
		return last->Stop();
	} );
}

/*
================
idEditSession::AskPreviewer
================
*/
editResult_t<idJson> idEditSession::AskPreviewer( const idJson &request,
	const editStates_t &ingredients, const std::filesystem::path &folder ) {
	if ( const auto saved = CheckSaved( "the picture" ); !saved ) {
		return std::unexpected( saved.error() );
	}

	const editStates_t declFiles = EditPreviewer_DeclFiles( decls );
	if ( previewer && !previewer->IsCurrent( ingredients, declFiles ) ) {
		previewer.reset();
	}
	if ( !previewer ) {
		const auto variables = GetVariables();
		if ( !variables ) {
			return std::unexpected( variables.error() );
		}

		auto started = idEditPreviewer::Start(
			settings.programs, *variables, folder, declFiles );
		if ( !started ) {
			return std::unexpected( started.error() );
		}
		previewer = *std::move( started );
	}

	std::vector<std::string> said;
	editResult_t<idJson> result = previewer->Ask( request, ingredients, said );
	for ( const std::string &warning : said ) {
		AddWarning( warning );
	}

	// the next one gets another try
	const bool hasFailed = !result
		&& ( result.error().code == EDIT_NO_GPU
			|| result.error().code == EDIT_PREVIEW_FAILED );
	if ( hasFailed || !previewer->IsRunning() ) {
		previewer.reset();
	}
	return result;
}

idEditSession idEditSession::Separate() const {
	editSettings_t readOnly = settings;

	readOnly.saving = EDIT_SAVE_NEVER;
	return idEditSession( table, engine, std::move( readOnly ) );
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

// Documents are saved in the project. To have none is an error only then
editResult_t<void> idEditSession::OpenContent() {
	if ( settings.project.empty() ) {
		return {};
	}
	return GetProject().transform( []( const idEditProject * ) {} );
}

// The files of all operations since the last time, each of them once
idJson idEditSession::TakeUnsaved() {
	std::vector<editFileChange_t> written;
	for ( editFileChange_t &change : std::exchange( unsaved, {} ) ) {
		if ( !std::ranges::contains(
				 written, change.path, &editFileChange_t::path ) ) {
			written.push_back( std::move( change ) );
		}
	}
	return FilesToJson( written );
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

	if ( const auto opened = OpenContent(); !opened ) {
		return std::unexpected( opened.error() );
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
	if ( settings.saving == EDIT_SAVE_AT_END
		|| settings.saving == EDIT_SAVE_BY_HAND ) {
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
idEditSession::RunAll

The files are written once, after the last one
================
*/
editAnswer_t idEditSession::RunAll(
	std::string_view step, std::span<const editCall_t> calls ) {
	return Answer( [&]() -> editResult_t<idJson> {
		struct saving_t {
			editSaving_t &value;
			editSaving_t  before;

			~saving_t() { value = before; }
		} saving{ settings.saving, settings.saving };

		idEditStep whole( history, std::string( step ), settings.author );
		if ( settings.saving == EDIT_SAVE_EACH ) {
			settings.saving = EDIT_SAVE_BY_HAND;
		}

		idJson results = idJson::Array();
		for ( const editCall_t &call : calls ) {
			editResult_t<idJson> result =
				RunOperation( call.operation, call.parms );
			if ( !result ) {
				return result;
			}
			results.Append( std::move( *result ) );
		}
		whole.Commit();

		idJson result = idJson::Object( { { "results", results } } );
		if ( saving.before == EDIT_SAVE_EACH ) {
			if ( const auto saved = documents.Save(); !saved ) {
				documents.CloseChanged();
				return std::unexpected( saved.error() );
			}
			result.Set( "files", TakeUnsaved() );
		}
		return result;
	} );
}

/*
================
idEditSession::Save
================
*/
editAnswer_t idEditSession::Save() {
	return Answer( [&]() -> editResult_t<idJson> {
		return OpenContent()
			.and_then( [&] { return documents.Save(); } )
			.transform( [&] {
				return idJson::Object( { { "files", TakeUnsaved() } } );
			} );
	} );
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

		return idJson::Object( { { "files", TakeUnsaved() } } );
	} );
}
