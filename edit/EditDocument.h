// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditText.h"

class idEditHistory;

/*
==============================================================================

    A document that is edited

    Text, and what a derived class knows about it. Whatever changes a
    document ends in Change, and Change tells the history: no operation can
    forget to be undone.

    Parts of a document, the entities of a map, can have ids. An id belongs to
    a part as long as the document is open: what was deleted comes back with
    the id it had. Text can't say that, so the history keeps them as well.

==============================================================================
*/

// the ids of the parts, in the order of the text
using editIds_t = std::vector<int>;

class idEditDocument {
	friend class idEditHistory;

public:
	idEditDocument() = default;
	virtual ~idEditDocument();

	// the history knows it by its address
	idEditDocument( const idEditDocument & ) = delete;
	idEditDocument &operator=( const idEditDocument & ) = delete;

	// What the document is made of, once after it was constructed. A name has
	// no file yet if the text has none
	editResult_t<void> Open( idEditText start, std::string startName );

	const idEditText &Text() const { return text; }

	// The name in errors: the path, or what the document is called without one.
	// Another path changes it only if it was the path
	const std::string &Name() const { return name; }

	editResult_t<void> Save() { return text.Save(); }
	editResult_t<void> SaveAs( const std::string &path, bool overwrite );

	// See idEditText::Rebase
	editResult_t<std::string> Rebase( const std::string &path ) {
		return text.Rebase( path );
	}

	// Replace text. Hunks go up and don't overlap. If the text is damaged by
	// it nothing changes, and the error says where
	editResult_t<void> Change( editHunks_t hunks );

protected:
	idEditText  text;
	std::string name;

	// The text has changed, hunks say where, or it is new and there are none.
	// If this fails it has to leave everything as it was before
	virtual editResult_t<void> Parse( const editHunks_t &hunks ) = 0;

	virtual const editIds_t *Ids() const { return nullptr; }
	virtual void RestoreIds( const editIds_t & ) {}

	// an error at a place of the text
	std::unexpected<editError_t> ErrorAt(
		size_t offset, editErrorCode_t code, std::string message ) const;

private:
	idEditHistory *history = nullptr;

	// change without a record, as undo does
	editResult_t<void> Apply( const editHunks_t &hunks );
};
