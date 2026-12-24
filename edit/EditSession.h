// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "EditOperation.h"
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
	editResult_t               result;
	std::vector<editWarning_t> warnings;

	idJson ToJson() const;
};

// What the person or the program at the other end has chosen
struct editSettings_t {
	std::filesystem::path data;       // has base/ or demo/ in it, or empty
	std::string           dataSource; // who said so
	std::filesystem::path project;    // its folder, or empty
	std::filesystem::path programs;   // the folder that has sktech4 in it
};

/*
==============================================================================

    A session

    Runs operations one after another and keeps what they share: the project,
    the engine and, from step 3.1.2 on, open documents and their history.

==============================================================================
*/

class idEditSession {
public:
	idEditSession( const idEditOperationTable &table, idEditEngine &engine,
		editSettings_t settings );

	// Never throws. Unknown names, wrong parameters and errors of the engine
	// are answers like any other
	editAnswer_t Run( std::string_view name, const idJson &parms );

	const editSettings_t &GetSettings() const { return settings; }

	// the project, which is read when the first operation asks for it
	std::expected<const idEditProject *, editError_t> GetProject();

	// The data folder and the project as variables of the engine, an error
	// without a data folder
	std::expected<editVariables_t, editError_t> GetVariables();

	// a warning that did not come from common->Warning
	void AddWarning( std::string_view text );

private:
	const idEditOperationTable  &table;
	idEditEngine                &engine;
	editSettings_t               settings;
	std::optional<idEditProject> project;
	std::vector<editWarning_t>   warnings;

	editResult_t RunOperation( std::string_view name, const idJson &parms );
};
