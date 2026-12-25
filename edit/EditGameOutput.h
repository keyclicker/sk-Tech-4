// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../sys/sys_process.h"
#include "EditError.h"

/*
==============================================================================

    What a game prints

    Read line by line, for what an exit code doesn't tell: a map that ends in
    an error drops the player to the menu, and the game goes on.

==============================================================================
*/

class idEditGameOutput {
public:
	// `name` is for messages. Other programs with the engine in them print the
	// same, and fail with a code of their own
	explicit idEditGameOutput( std::string name = "the game",
		editErrorCode_t                    failure = EDIT_GAME_FAILED )
		: name( std::move( name ) ), failure( failure ) {}

	void ReadLine( std::string_view line );
	void ReadFile( const std::filesystem::path &log );

	// each once, a warning comes again in the summary after a load
	const std::vector<std::string> &Warnings() const { return warnings; }

	// What went wrong with a game that has ended, nothing if all went well
	std::optional<editError_t> Explain(
		const sysProcessResult_t &result ) const;

private:
	std::string              name;
	editErrorCode_t          failure;
	std::vector<std::string> warnings;
	std::string              error; // the first one

	bool   isInStack = false;
	idJson stack = idJson::Array();
};
