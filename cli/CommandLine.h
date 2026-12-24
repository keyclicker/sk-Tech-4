// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "../edit/EditOperation.h"

/*
==============================================================================

    What sk4 was asked to do

    The names of operations and their parameters come from the table. Here is
    only what belongs to sk4: --json, --output, --data, --project, --verbose,
    --dry-run, --atomic, --help and the commands `describe` and `batch`.

==============================================================================
*/

enum toolCommand_t {
	TOOL_HELP,
	TOOL_DESCRIBE,
	TOOL_BATCH,
	TOOL_RUN
};

enum toolOutput_t {
	OUTPUT_AUTO, // text for a person, JSON for a program
	OUTPUT_TEXT,
	OUTPUT_JSON
};

struct commandLine_t {
	toolCommand_t            command = TOOL_HELP;
	std::vector<std::string> words; // what the help is about, or `describe`
	const idEditOperation   *operation = nullptr; // to run
	idJson                   parms = idJson::Object();

	std::optional<std::string> json; // of --json, `-` is stdin
	std::optional<std::string> data;
	std::optional<std::string> project;
	toolOutput_t               output = OUTPUT_AUTO;
	bool                       isVerbose = false; // the engine may print
	bool                       isDryRun = false;
	bool                       isAtomic = false; // a batch saves all or nothing
};

class idCommandLineParser {
public:
	explicit idCommandLineParser( const idEditOperationTable &table )
		: table( table ) {}

	std::expected<commandLine_t, editError_t> Parse(
		std::vector<std::string> arguments );

	// What was found up to an error. How to answer it depends on --output
	const commandLine_t &GetLine() const { return line; }

private:
	using parsed_t = std::expected<void, editError_t>;

	const idEditOperationTable &table;
	std::vector<std::string>    arguments;
	size_t                      next = 0;
	commandLine_t               line;
	bool                        wantsHelp = false;

	parsed_t ParseOption( std::string_view argument );
	parsed_t ParseWord( const std::string &word );
	parsed_t AddPositional( const std::string &word );
	parsed_t AddParm( const editParm_t &parm, const std::string &text );
	std::expected<std::string, editError_t> TakeValue(
		const std::string &name, const std::optional<std::string> &value );
};
