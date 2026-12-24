// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "EditDiff.h"

/*
==============================================================================

    A project

    A folder with a project.json, and in it a folder with the content, which
    the engine takes as `fs_game`. Where the game data is belongs to the
    machine and is not in the project.

==============================================================================
*/

// what `game` in a project.json may be
extern const std::vector<const char *> editGames;

// cvars and their values
using editVariables_t = std::vector<std::pair<std::string, std::string>>;

class idEditProject {
public:
	static constexpr char FILE_NAME[] = "project.json";

	// what tools and the game keep in the project, not for its repository
	static constexpr char LOCAL_FOLDER[] = ".sk4";

	// tests of the project, which are not content of the game
	static constexpr char TEST_FOLDER[] = "tests";

	std::filesystem::path folder;
	std::string           name;
	std::string           game = BASE_GAMEDIR; // what it builds on
	std::string           content;             // a folder in the project
	std::string           startMap;            // may be empty

	static std::expected<idEditProject, editError_t> Open(
		const std::filesystem::path &folder );

	// Make the folder with its project.json, the folder for the content, and a
	// .gitignore, or add to the one that is there. Without a name for the
	// content it is made from the name of the project Gives the files that it
	// writes, or would write in a dry run
	editResult_t<std::vector<editFileChange_t>> Create( bool isDryRun );

	// Where the game has its saves and its configuration when it plays the
	// project. Those of the user belong to another game
	std::filesystem::path SaveFolder() const {
		return folder / LOCAL_FOLDER / "save";
	}

	idJson ToJson() const;

private:
	std::expected<void, editError_t> CheckContent() const;
	editFileChange_t IgnoreLocalFolder( std::string &text ) const;
};

// Is there a game in this folder?
bool EditData_IsValid( const std::filesystem::path &data );

// What tells the engine to use this data, with a project or without
editVariables_t EditData_Variables(
	const std::filesystem::path &data, const idEditProject *project );
