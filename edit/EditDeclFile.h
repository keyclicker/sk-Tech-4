// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "EditDocument.h"
#include "EditMapParser.h"

/*
==============================================================================

    A file of decls as a document

    It finds the decls of a file as idDeclFile of the engine does, with the
    same lexer, and remembers where they are. What is in their braces is up to
    the parser of each type and doesn't matter here.

    The engine reads damaged files and skips what it can't use. So does this:
    a damaged file can be opened and repaired, and Problems() says what is
    wrong.

==============================================================================
*/

struct editDeclType_t {
	const char *name; // the word before the name of a decl
	declType_t  type;
	const char *help;
	declType_t  home; // the type whose folder it is in
};

// a folder that the engine or the game reads decls from
struct editDeclFolder_t {
	const char *folder;
	const char *extension;
	declType_t  type; // of decls that don't say it
};

std::span<const editDeclType_t> EditDecl_Types();
// in the order they are read, the first decl of a name is the one that counts
std::span<const editDeclFolder_t> EditDecl_Folders();

const char *EditDecl_TypeName( declType_t type );
// where new decls of a type go
const editDeclFolder_t &EditDecl_FolderForType( declType_t type );
// DECL_MAX_TYPES if there is no such type
declType_t EditDecl_TypeFromName( std::string_view name );
// the folder that a file is read with, nullptr if it isn't
const editDeclFolder_t *EditDecl_FolderForPath( std::string_view path );

// a name as the engine compares it: lower case, slashes and no extension
std::string EditDecl_CanonicalName( std::string_view name );
// Whether the engine reads the name everywhere without quotes. All decls of
// the game have such names
bool EditDecl_IsPlainName( std::string_view name );

struct editDecl_t {
	declType_t  type;
	std::string name; // canonical

	mapRange_t range; // from the type, or the name, to the closing brace
	mapRange_t nameRange;
	mapRange_t body; // with the braces

	int line; // where the range starts
};

struct editDeclProblem_t {
	std::string message;
	int         line;
};

// A key of an entityDef. In the ranges are the quotes, too
struct editDeclKey_t {
	std::string key;
	std::string value;
	mapRange_t  keyRange;
	mapRange_t  valueRange;
	int         line;
};

class idEditDeclFile final : public idEditDocument {
public:
	const std::vector<editDecl_t> &Decls() const { return decls; }
	const std::vector<editDeclProblem_t> &Problems() const { return problems; }

	// the first with the canonical name, or nullptr
	const editDecl_t *Find( declType_t type, std::string_view declName ) const;

	std::string_view TextOf( const editDecl_t &decl ) const {
		return decl.range.In( text.Bytes() );
	}

	// The keys of an entityDef or a mapDef, up to the first that is damaged:
	// then there is a problem at the end of the list
	std::vector<editDeclKey_t> KeysOf( const editDecl_t &decl,
		std::vector<editDeclProblem_t> *keyProblems = nullptr ) const;

	//
	// Changes, of a decl in Decls(). Everything around it keeps its bytes
	//

	// The text is all of the decl, or its braces and what is in them. It has
	// to be this one decl and nothing else
	editResult_t<void> Replace( const editDecl_t &decl, std::string_view text );
	// the same at the end of the file
	editResult_t<void> Add(
		declType_t type, std::string_view declName, std::string_view text );
	// comments right above it go with it
	editResult_t<void> Remove( const editDecl_t &decl );

	// A key of an entityDef. A new one goes behind the others
	editResult_t<void> SetKey(
		const editDecl_t &decl, std::string_view key, std::string_view value );
	// fails with EDIT_NOT_FOUND if it is inherited, or not there
	editResult_t<void> RemoveKey(
		const editDecl_t &decl, std::string_view key );

protected:
	editResult_t<void> Parse( const editHunks_t &hunks ) override;

private:
	std::vector<editDecl_t>        decls;
	std::vector<editDeclProblem_t> problems;

	editHunk_t Hunk( mapRange_t range, std::string inserted ) const;
	editHunk_t RemoveLines( mapRange_t range ) const;
	editResult_t<std::string> CompleteText( declType_t type,
		std::string_view declName, std::string_view given ) const;
};
