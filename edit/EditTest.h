// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "EditBatch.h"
#include "EditOperation.h"

/*
==============================================================================

    Tests of a project

    A file in `tests/` with a JSON object on each line. One with a "test" in it
    begins a test, with its name and what `game.start` takes. The lines after
    it are those of a batch, for this one game:

    {"test": "the door opens", "map": "level"}
    {"operation": "game.trigger", "parameters": {"entity": "door_1"}}
    {"operation": "game.wait", "parameters": {"entity": "door_1",
        "property": "door.state", "equals": "open"}}

    (on one line each). Empty lines and those that begin with // are left out.

==============================================================================
*/

struct editTestLine_t {
	int        number; // in the file, from 1
	editCall_t call;
};

struct editTest_t {
	std::string                 name;
	std::string                 file; // in the project, for people
	int                         line; // where it begins
	idJson                      start = idJson::Object(); // for `game.start`
	std::vector<editTestLine_t> lines;

	// what its folder is called, unique in the file
	std::string FolderName() const;
};

// All tests in a file. Names and parameters of operations are checked, so a
// typing mistake is found before a game starts
editResult_t<std::vector<editTest_t>> EditTest_ReadFile(
	const std::filesystem::path &path, const std::string &name,
	const idEditOperationTable &table );

struct editTestResult_t {
	bool        hasPassed;
	idJson      json; // for the answer
	int         line = 0;
	std::string message; // why it failed
};

// Play a test in a game of its own. If it fails, `folder` has what there is to
// see: the log, the state of the game and a picture
editTestResult_t EditTest_Run( const idEditSession &session,
	const editTest_t &test, const std::filesystem::path &folder );
