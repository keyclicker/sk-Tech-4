// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "EditBatch.h"
#include "EditDecls.h"
#include "EditDocuments.h"
#include "EditLiveGame.h"
#include "EditOperation.h"
#include "EditPreviewer.h"
#include "EditProject.h"

/*
==============================================================================

    The engine below a session

    sk4 starts the parts that an operation needs. In the editor all of them
    run already.

    While an operation runs, common->Error ends it with an idException, and
    common->FatalError with an idEditFatalException.

==============================================================================
*/

class idEditFatalException : public idException {
public:
	using idException::idException;
};

class idEditEngine {
public:
	virtual ~idEditEngine() = default;

	// start what isn't running yet
	virtual std::expected<void, editError_t> Start(
		editNeeds_t needs, const editVariables_t &variables ) = 0;

	// what common->Warning said since the last call
	virtual std::vector<std::string> TakeWarnings() = 0;
};

// what an operation has to say
struct editAnswer_t {
	editResult_t<idJson>       result;
	std::vector<editWarning_t> warnings;

	idJson ToJson() const;
};

// when the changes of an operation get into the files
enum editSaving_t {
	EDIT_SAVE_EACH,    // after every operation
	EDIT_SAVE_AT_END,  // all of them in Finish, if none has failed
	EDIT_SAVE_BY_HAND, // when somebody calls Save
	EDIT_SAVE_NEVER    // a dry run: answers have the changes as diffs
};

// What the person or the program at the other end has chosen
struct editSettings_t {
	std::filesystem::path data;       // has base/ or demo/ in it, or empty
	std::string           dataSource; // who said so
	std::filesystem::path project;    // its folder, or empty
	std::filesystem::path programs;   // the folder that has sktech4 in it

	editSaving_t saving = EDIT_SAVE_EACH;
	std::string  author; // of the steps in the history
};

/*
==============================================================================

    A session

    Runs operations one after another and keeps what they share: the project,
    the engine, the open documents and their history.

    An operation that changes something is one step of the history. If it
    fails, or its files can't be written, nothing has changed. Its result is
    an object, and gets `files` from here: what was written, or with `dryRun`
    what would have been, with diffs.

==============================================================================
*/

class idEditSession {
public:
	idEditSession( const idEditOperationTable &table, idEditEngine &engine,
		editSettings_t settings );

	// Never throws. Unknown names, wrong parameters and errors of the engine
	// are answers like any other
	editAnswer_t Run( std::string_view name, const idJson &parms );

	// Several operations as one step of the history, with a name of its own. If
	// one fails nothing has changed. The result has `results` with one for
	// each, and all `files`
	editAnswer_t RunAll(
		std::string_view step, std::span<const editCall_t> calls );

	// With EDIT_SAVE_BY_HAND: write what has changed since the last time. The
	// files are in the answer
	editAnswer_t Save();

	// The end of a session with EDIT_SAVE_AT_END: write everything or nothing.
	// The files are in the answer
	editAnswer_t Finish();

	const editSettings_t &GetSettings() const { return settings; }
	const idEditOperationTable &Operations() const { return table; }

	idEditDocuments &Documents() { return documents; }
	idEditHistory &History() { return history; }

	// The decls as they are now. Places from an earlier call are gone
	editResult_t<const idEditDecls *> Decls();

	// For an operation that writes files by itself: write none if it is true,
	// and tell of each with AddFile either way
	bool IsDryRun() const { return settings.saving == EDIT_SAVE_NEVER; }
	void AddFile( editFileChange_t file );

	// the project, which is read when the first operation asks for it
	std::expected<const idEditProject *, editError_t> GetProject();

	// The data folder and the project as variables of the engine, an error
	// without a data folder
	std::expected<editVariables_t, editError_t> GetVariables();

	// a warning that did not come from common->Warning
	void AddWarning( std::string_view text );

	// What the engine warned about until now, for an operation whose result
	// it is. It won't be in the warnings of the answer
	std::vector<editWarning_t> TakeEngineWarnings();

	// Start a game. There is one at a time, and it ends with the session
	editResult_t<idEditLiveGame *> StartGame( const editLiveGame_t &setup );

	// The one that runs. An error if none does
	editResult_t<idEditLiveGame *> Game();
	editResult_t<void> StopGame();
	// the same if nobody cares how it ends
	void DropGame() { game.reset(); }

	// what the game answers to an operation
	editResult_t<idJson> AskGame(
		std::string_view operation, const idJson &parms );

	// Let a program with a GPU draw a picture of assets, see EditPreviewer.h.
	// It is started when somebody asks, and ends with the session. `folder` is
	// for what it prints
	editResult_t<idJson> AskPreviewer( const idJson &request,
		const editStates_t &ingredients, const std::filesystem::path &folder );

	// Another session with nothing open, that writes no files: for operations
	// that have to begin from what is on disk
	idEditSession Separate() const;

	// whether a file on disk belongs to the content of the project
	bool IsInProject( const editOrigin_t &origin );

private:
	const idEditOperationTable  &table;
	idEditEngine                &engine;
	editSettings_t               settings;
	std::optional<idEditProject> project;
	std::vector<editWarning_t>   warnings;

	// documents tell the history when they go, so it goes last
	idEditHistory                 history;
	idEditDocuments               documents{ history };
	idEditDecls                   decls{ documents };
	std::vector<editFileChange_t> files;             // of the operation
	std::vector<editFileChange_t> unsaved;           // for Finish
	bool                          hasFailed = false; // an operation has

	std::unique_ptr<idEditLiveGame>  game;
	std::unique_ptr<idEditPreviewer> previewer;

	template<class function_t>
	editAnswer_t Answer( const function_t &function );

	editResult_t<idJson> RunOperation(
		std::string_view name, const idJson &parms );
	editResult_t<idJson> RunChange(
		const idEditOperation &operation, const idEditParms &parms );
	editResult_t<void> OpenContent();
	editResult_t<void> CheckSaved( const char *who ) const;
	idJson TakeUnsaved();
	idJson FilesToJson( const std::vector<editFileChange_t> &list ) const;
};
