// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditSession.h"

/*
==============================================================================

    Checks decls with the parsers of the engine

    The decl manager has the decls as they were when it started, so it gets
    the text of those that have changed since then, saved or not. What a decl
    refers to is parsed with it: the tables of a material, the parents of an
    entityDef.

    The parser of `model` is in the game, which doesn't run here. Of these
    only the braces are checked.

==============================================================================
*/

struct editDeclCheck_t {
	std::vector<editWarning_t> problems;
	std::vector<std::string>   damaged; // names of decls the engine gives up
	std::vector<std::string>   notParsed;

	std::vector<editDeclPlace_t> checked;
};

class idEditDeclCheck {
public:
	// Needs EDIT_NEEDS_DECLS
	idEditDeclCheck( idEditSession &session, const idEditDecls &decls );

	void Check( const editDeclPlace_t &place );
	// what is wrong in a file outside of its decls, and what others hide
	void CheckFile( const editDeclSource_t &source );

	editDeclCheck_t Take() { return std::move( result ); }

private:
	idEditSession     &session;
	const idEditDecls &decls;
	editDeclCheck_t    result;

	static bool IsParsed( declType_t type );
	void Update();
};
