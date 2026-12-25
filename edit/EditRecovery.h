// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditSession.h"

/*
==============================================================================

    What a crash must not take

    A session that saves by hand can have hours of work in it that no file
    has. This keeps a copy of it in `.sk4/unsaved` of the project, never where
    the files of the user are:

        .sk4/unsaved/index.json       the paths, and what they were made from
        .sk4/unsaved/maps/a.map       the whole text

    The next session finds it. Nothing is written over until somebody has
    decided what to do with it.

    Two sessions in one project at the same time share the folder, and the
    last one wins.

==============================================================================
*/

struct editUnsaved_t {
	std::string path;
	std::string base; // see idEditDocuments::BaseOf
};

class idEditRecovery {
public:
	// Looks for what an earlier session has left
	explicit idEditRecovery( idEditSession &session );

	const std::vector<editUnsaved_t> &Found() const { return found; }
	// Whether the file is still the one that the changes were made to. If not,
	// a save after Restore takes somebody else's changes away
	editResult_t<bool> Fits( const editUnsaved_t &unsaved );

	// Take the changes over, as a step that can be undone. Nothing is found
	// after that
	editResult_t<void> Restore();
	// Found or our own, it is gone
	editResult_t<void> Discard();

	// Copy what isn't saved, if it has changed since the last time, and remove
	// copies of what is saved by now. Does nothing without a project, or while
	// there is something found
	editResult_t<void> Write();

private:
	idEditSession             &session;
	std::filesystem::path      folder; // empty without a project
	std::vector<editUnsaved_t> found;

	struct copy_t {
		editUnsaved_t unsaved;
		uint64_t      hash = 0; // of the text
	};
	std::vector<copy_t> written;

	std::filesystem::path IndexFile() const { return folder / "index.json"; }
	void ReadIndex();
	editResult_t<void> WriteIndex( const std::vector<copy_t> &copies ) const;
};
