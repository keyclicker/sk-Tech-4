// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "EditText.h"

class idEditDocument;

/*
==============================================================================

    History of the documents that are edited together

    Documents write it themselves, see idEditDocument::Change. A step is what
    one undo takes back. It has a name and an author, and can cover several
    documents. A change without a step around it is a step of its own.

        {
            idEditStep step( history, "entity.rename", "agent" );
            ...                     // changes, or steps inside of this one
            step.Commit();          // without it they are taken back
        }

    Every document has its order of steps, and steps without a common
    document don't depend on each other. So one can undo in one map without
    touching what was done later in another.

==============================================================================
*/

// what a step did to one document
struct editChange_t {
	idEditDocument *document;
	editHunks_t     hunks;

	// of its parts, before and after. Only if there are other parts now
	std::optional<std::pair<std::vector<int>, std::vector<int>>> ids;
};

struct editStep_t {
	std::string               name;
	std::string               author;
	std::string               mergeKey;
	std::vector<editChange_t> changes;
	bool                      undone = false;

	const editChange_t *Find( const idEditDocument *document ) const;
	bool SharesDocument( const editStep_t &other ) const;
};

// Hears of every change of an attached document, when undone and redone as
// well. The text is changed already
class idEditListener {
public:
	virtual ~idEditListener() = default;

	virtual void DocumentChanged(
		const idEditDocument &document, const editHunks_t &hunks ) = 0;
};

class idEditHistory {
	friend class idEditDocument;

public:
	idEditHistory() = default;
	~idEditHistory();

	idEditHistory( const idEditHistory & ) = delete;
	idEditHistory &operator=( const idEditHistory & ) = delete;

	// A document leaves by itself when it is destroyed, and takes what the
	// steps say of it with it
	void Attach( idEditDocument &document );
	void Detach( idEditDocument &document );

	void AddListener( idEditListener &listener );
	void RemoveListener( idEditListener &listener );

	// Steps can be inside each other, idEditStep does it safely. Steps in a
	// row with the same name, author and merge key, which isn't empty, become
	// one: a drag has a key of its own
	void Begin(
		std::string name, std::string author, std::string mergeKey = {} );
	void End();
	void Cancel(); // take the changes since Begin back

	// The last step, or the last that touched the document. Fails with
	// EDIT_NOTHING_TO_UNDO, or with EDIT_STEP_BLOCKED if a later step in
	// another document builds on it
	editResult_t<void> Undo( const idEditDocument *document = nullptr );
	editResult_t<void> Redo( const idEditDocument *document = nullptr );

	// the oldest first. Those that are undone can be redone
	const std::vector<editStep_t> &Steps() const { return steps; }

private:
	std::vector<editStep_t>       steps;
	std::vector<editStep_t>       open; // the innermost is the last
	std::vector<idEditDocument *> documents;
	std::vector<idEditListener *> listeners;

	void Record( editChange_t change );
	editResult_t<void> Apply( const editChange_t &change, bool back );
	void Tell( const idEditDocument &document, const editHunks_t &hunks );
	void Append( editStep_t step );
	void ForgetUndone( const editStep_t &step );
	editResult_t<void> Apply( const editStep_t &step, bool back );
	static void Combine( editStep_t &into, const editStep_t &from );
};

// A step for as long as the object lives
class idEditStep {
public:
	idEditStep( idEditHistory &history, std::string name, std::string author,
		std::string mergeKey = {} )
		: history( history ) {
		history.Begin(
			std::move( name ), std::move( author ), std::move( mergeKey ) );
	}
	~idEditStep() {
		if ( !committed ) {
			history.Cancel();
		}
	}

	idEditStep( const idEditStep & ) = delete;
	idEditStep &operator=( const idEditStep & ) = delete;

	// the step ends here, once
	void Commit() {
		committed = true;
		history.End();
	}

private:
	idEditHistory &history;
	bool           committed = false;
};
