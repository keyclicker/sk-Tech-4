// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "EditPrimitive.h"
#include "EditResult.h"
#include "../idlib/Json.h"

class idEditSession;

/*
==============================================================================

    Operations

    Everything that can be done to a project, by name. An operation describes
    itself: its parameters and their types, what it needs, whether it changes
    something. The command line, the help and the JSON Schema come from this
    description, and so does the check of the parameters: the function of an
    operation gets only what is valid.

==============================================================================
*/

enum editParmType_t {
	EDIT_STRING, // engine text
	EDIT_PATH,   // a path of the OS
	EDIT_NUMBER,
	EDIT_INTEGER,
	EDIT_BOOL,
	EDIT_VECTOR, // three numbers
	EDIT_VALUE,  // a string, a number, true or false
	EDIT_ENUM,   // one of the strings in `values`
	EDIT_LIST,   // of what `elements` says
	EDIT_KEYS    // keys of an entity with their values, an object of strings
};

struct editParm_t {
	const char    *name; // like `startMap`, sk4 has --data, --json, --output...
	const char    *help;
	editParmType_t type = EDIT_STRING;

	bool   required = false;
	idJson defaultValue; // null if there is none

	// On a command line it needs no name, in the order of the table. A list
	// takes the rest of the line, and so do keys: `name=value`
	bool positional = false;

	std::vector<const char *> values;
	editParmType_t            elements = EDIT_STRING;
};

// Parameters that have been checked. Those with a default are always there
class idEditParms {
public:
	explicit idEditParms( idJson parms ) : parms( std::move( parms ) ) {}

	bool Has( std::string_view name ) const { return parms.Find( name ); }

	// the parameter has to be there and of this type
	std::string GetString( std::string_view name ) const;
	std::filesystem::path GetPath( std::string_view name ) const;
	double GetNumber( std::string_view name ) const;
	int GetInteger( std::string_view name ) const;
	bool GetBool( std::string_view name ) const;
	idVec3 GetVector( std::string_view name ) const;
	editKeys_t GetKeys( std::string_view name ) const;
	const idJson &Get( std::string_view name ) const;
	const idJson &All() const { return parms; }

	// lists
	std::vector<std::string> GetStrings( std::string_view name ) const;
	std::vector<double> GetNumbers( std::string_view name ) const;
	std::vector<int> GetIntegers( std::string_view name ) const;
	std::vector<idVec3> GetVectors( std::string_view name ) const;

private:
	idJson parms;
};

// What has to run for an operation. One needs what is before it as well
enum editNeeds_t {
	EDIT_NEEDS_NOTHING,
	EDIT_NEEDS_FILES,
	EDIT_NEEDS_DECLS
};

// Gives an object
using editFunction_t = editResult_t<idJson> ( * )(
	idEditSession &session, const idEditParms &parms );

class idEditOperation {
public:
	const char             *name; // a noun, a dot and a verb: `entity.set`
	const char             *help; // a sentence
	std::vector<editParm_t> parms;
	editNeeds_t             needs = EDIT_NEEDS_NOTHING;
	bool                    changes = false;

	// It writes files by itself instead of changing documents, and asks the
	// session if it may
	bool writesFiles = false;

	editFunction_t function;

	// The member of the result that a person wants to see, all of it if empty
	const char *text = "";

	const editParm_t *FindParm( std::string_view name ) const;

	// Everything that is wrong with parameters of the wrong type or name is
	// found here
	std::expected<idEditParms, editError_t> Check( const idJson &parms ) const;

	// the parameters as JSON Schema, and the rest beside it
	idJson Describe() const;
};

// All operations that there are
class idEditOperationTable {
public:
	void Add( idEditOperation operation );

	const idEditOperation *Find( std::string_view name ) const;
	const std::deque<idEditOperation> &GetOperations() const {
		return operations;
	}

private:
	std::deque<idEditOperation> operations; // they never move
};
