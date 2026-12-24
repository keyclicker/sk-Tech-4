// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "EditText.h"

/*
==============================================================================

    Differences for people, in the unified format of diff and Git

    A change knows where it is, so nothing has to be searched for in the rest
    of a map with many megabytes. The hunks are those of the change, what
    comes out are whole lines.

==============================================================================
*/

// A file that an operation has written or, in a dry run, would have
struct editFileChange_t {
	std::string           path;  // in the game or, for others, in the project
	std::filesystem::path file;  // where it is written
	bool                  isNew; // nothing in the project is overwritten
	std::string           diff;  // UTF-8
};

struct editDiffNames_t {
	std::string before; // empty for a file that wasn't there
	std::string after;
};

// `after` is the text as the hunks have made it. Empty if they change nothing
std::string EditDiff_Unified( const editDiffNames_t &names,
	std::string_view after, const editHunks_t &hunks );
