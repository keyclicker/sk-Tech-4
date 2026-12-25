// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditorLevel.h"

/*
==============================================================================

    What is wrong with the level

    What map.check finds, and what the compiler has said. A click leads to it.

==============================================================================
*/

struct editorProblem_t {
	bool         isError = false;
	std::string  message; // UTF-8
	std::string  where;   // for the user
	editorItem_t item;    // -1 if it is nowhere
};

class idEditorProblems {
public:
	// Look again. Fails if the operation does
	editResult_t<void> Check(
		idEditSession &session, const idEditorLevel &level );
	// An answer of `sk4 map compile`. Those of an earlier one are gone
	void TakeAnswer( const idJson &answer, const idEditorLevel &level );
	void Clear();

	int NumErrors() const;
	int NumWarnings() const;

	// The way from an entity to the outside. Empty if there is no leak
	const std::vector<idVec3> &Leak() const { return leak; }

	// Returns the one that was chosen. `wantsCheck` is true if the user wants
	// to know it again
	const editorProblem_t *Describe(
		idKit &ui, const idEditorLevel &level, bool &wantsCheck );

private:
	std::vector<editorProblem_t> found;    // by map.check
	std::vector<editorProblem_t> compiled; // by the compiler
	std::vector<idVec3>          leak;
	int                          checked = -1; // revision of the level

	const editorProblem_t &At( int row ) const;
};
