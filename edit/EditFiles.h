// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "EditResult.h"

class idFile;

/*
==============================================================================

    The files that the engine finds, in the project and in the pk4 files

    Paths are those of the game, `maps/game/a.map`. What is changed and not
    saved is in idEditDocuments.

==============================================================================
*/

using editFileList_t = std::vector<std::string>;

editFileList_t EditFiles_Folders( const std::string &folder );
// The files of one folder. An empty extension is for all, others have a dot
editFileList_t EditFiles_In( const std::string &folder, const char *extension );
// the same with the folders below
editFileList_t EditFiles_Tree(
	const std::string &folder, const char *extension );

// Whether all of a name fits to a pattern, `*` is any text and `?` any
// character. Case doesn't matter
bool EditFiles_Matches( std::string_view name, std::string_view pattern );

// where the engine has a file from
struct editOrigin_t {
	bool        isPacked;
	std::string path; // of the OS: the pk4, or the file itself

	bool operator==( const editOrigin_t & ) const = default;

	idJson ToJson() const;
};

editOrigin_t EditFiles_Origin( idFile &file );

// nullptr if there is no such file
std::unique_ptr<idFile> EditFiles_Open( const std::string &path );
editResult_t<std::string> EditFiles_Read( idFile &file );

// When a file of the system was written, as a text to compare
std::string EditFiles_Written( const std::filesystem::path &path );

// Two texts that differ if somebody has written the file in between. Empty if
// there is none
std::string EditFiles_State( const std::string &path );
