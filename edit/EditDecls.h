// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "EditDeclFile.h"
#include "EditDocuments.h"
#include "EditFiles.h"

/*
==============================================================================

    All decls of the game and the project

    An index of the text: nothing is parsed, so it needs neither the game nor
    the renderer. The decl manager of the engine has the parsed decls, but
    not the ones that nobody has saved yet, and no places in the files.

    A file is scanned once and again when it has changed.

==============================================================================
*/

// a file with decls in it, changes that aren't saved included
struct editDeclSource_t {
	std::string                     path;
	editOrigin_t                    origin;
	const idEditDeclFile           *file;
	std::unique_ptr<idEditDeclFile> scanned; // unless it is a document
	bool                            isUnsaved;
};

struct editDeclPlace_t {
	const editDeclSource_t *source;
	const editDecl_t       *decl;

	std::string_view Text() const { return source->file->TextOf( *decl ); }
};

// a key of an entityDef, and the entityDef that it comes from
struct editInheritedKey_t {
	std::string key;
	std::string value;
	std::string from;
};

struct editInheritance_t {
	std::vector<editInheritedKey_t> keys;
	std::vector<std::string>        ancestors; // near ones first
	std::vector<std::string>        missing;   // inherited, but not there
};

class idEditDecls {
public:
	explicit idEditDecls( const idEditDocuments &documents )
		: documents( documents ) {}

	idEditDecls( const idEditDecls & ) = delete;
	idEditDecls &operator=( const idEditDecls & ) = delete;

	// Look at the files again. Places from before it are gone
	editResult_t<void> Refresh();

	const std::vector<editDeclSource_t> &Sources() const { return sources; }

	// The decls that count, in the order the engine finds them
	const std::vector<editDeclPlace_t> &Decls() const { return decls; }

	// nullptr if there is none. The name can be written in any way
	const editDeclPlace_t *Find( declType_t type, std::string_view name ) const;
	// one that EditDecl_CanonicalName has made
	const editDeclPlace_t *FindCanonical(
		declType_t type, std::string_view name ) const;

	// The keys of an entityDef as the game sees them, but without `inherit`,
	// and without `classname`, which is always the name
	editInheritance_t Inherit( const editDeclPlace_t &entityDef ) const;

private:
	const idEditDocuments        &documents;
	std::vector<editDeclSource_t> sources; // in the order they are read
	std::vector<editDeclPlace_t>  decls;
	std::unordered_map<std::string, size_t> byName; // in decls

	editResult_t<editDeclSource_t> Read( const std::string &path );
	void Inherit( const editDeclPlace_t &entityDef,
		editInheritance_t               &inheritance ) const;
};
