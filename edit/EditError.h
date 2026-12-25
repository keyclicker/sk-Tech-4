// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <string>

#include "../idlib/Json.h"

/*
==============================================================================

    Errors of the editing API

    They are values: a function that can fail returns std::expected with an
    editError_t. The code is for programs and never changes its name, the
    message is for people. An operation of the engine that ends in
    common->Error is turned into one of these by the session.

==============================================================================
*/

// the names, and what they mean, are in EditError.cpp
enum editErrorCode_t {
	// called wrong
	EDIT_BAD_JSON,
	EDIT_UNKNOWN_OPERATION,
	EDIT_INVALID_PARAMETER,

	// the operation failed
	EDIT_NOT_FOUND,
	EDIT_ALREADY_EXISTS,
	EDIT_AMBIGUOUS,
	EDIT_INVALID_FILE,
	EDIT_FILE_ERROR,
	EDIT_NO_DATA,
	EDIT_NO_PROJECT,
	EDIT_NOT_SUPPORTED,
	EDIT_NO_GAME,
	EDIT_NO_GPU,
	EDIT_GAME_FAILED,
	EDIT_PREVIEW_FAILED,
	EDIT_MAP_LEAKS,
	EDIT_TIMEOUT,
	EDIT_CHECK_FAILED,
	EDIT_TESTS_FAILED,
	EDIT_CHANGED_ON_DISK,
	EDIT_NOTHING_TO_UNDO,
	EDIT_STEP_BLOCKED,
	EDIT_BATCH_FAILED,

	// the engine broke
	EDIT_ENGINE_ERROR,
	EDIT_ENGINE_BROKEN,

	EDIT_NUM_ERROR_CODES
};

struct editError_t {
	editErrorCode_t code;
	std::string     message;
	std::string     file; // where, if it is about a place in a file
	int             line = 0;
	std::string     hint;       // what to do about it
	idJson          details;    // more for programs, an object or null
	int             column = 0; // in the line, 0 if nobody knows
};

// what the engine warned about while an operation ran
struct editWarning_t {
	std::string message;
	std::string file;
	int         line = 0;
};

// what a caller has to do about an error
enum editErrorKind_t {
	EDIT_CALLED_WRONG,
	EDIT_FAILED,
	EDIT_ENGINE_BROKE
};

const char *EditError_Name( editErrorCode_t code );
const char *EditError_Help( editErrorCode_t code );
editErrorKind_t EditError_Kind( editErrorCode_t code );

// Take the place out of a message of the engine: `file %s, line %d: %s` is how
// idLexer begins one
editWarning_t EditWarning_FromEngine( std::string_view text );
editError_t EditError_FromEngine( editErrorCode_t code, std::string_view text );

// as an answer has them, without what is empty
idJson EditWarning_ToJson( const editWarning_t &warning );
idJson EditError_ToJson( const editError_t &error );

// From another process, which says it in the same way. An unknown code is
// `otherwise`
editError_t EditError_FromJson( const idJson &json, editErrorCode_t otherwise );
