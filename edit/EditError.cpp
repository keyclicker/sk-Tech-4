// SPDX-License-Identifier: GPL-3.0-or-later

#include "../idlib/precompiled.h"

#include "EditError.h"

struct errorCodeInfo_t {
	const char *name;
	const char *help;
};

// in the order of editErrorCode_t
static constexpr errorCodeInfo_t errorCodes[] = {
	{ "bad-json", "the input is not JSON" },
	{ "unknown-operation", "there is no operation of this name" },
	{ "invalid-parameter",
		"a parameter is missing, unknown or has a wrong value" },

	{ "not-found", "what the operation works on is not there" },
	{ "already-exists", "what the operation makes is there already" },
	{ "invalid-file", "the content of a file is damaged" },
	{ "file-error", "the system can't read or write a file" },
	{ "no-data", "the operation needs game data, and nobody said where it is" },
	{ "no-project", "the operation needs a project, and there is none" },
	{ "not-supported", "this build can't do it" },
	{ "game-failed", "the game ended with an error" },
	{ "timeout", "it took longer than it may" },

	{ "engine-error", "the engine gave up on the operation" },
	{ "engine-crash", "the engine crashed" },
};
static_assert( std::size( errorCodes ) == EDIT_NUM_ERROR_CODES );

const char *EditError_Name( editErrorCode_t code ) {
	return errorCodes[code].name;
}

const char *EditError_Help( editErrorCode_t code ) {
	return errorCodes[code].help;
}

editErrorKind_t EditError_Kind( editErrorCode_t code ) {
	return code >= EDIT_ENGINE_ERROR ? EDIT_ENGINE_BROKE
		: code >= EDIT_NOT_FOUND     ? EDIT_FAILED
									 : EDIT_CALLED_WRONG;
}

/*
================
EditError_ToJson

An engine text may have a path in it, and that is UTF-8
================
*/
idJson EditError_ToJson( const editError_t &error ) {
	idJson json = idJson::Object( {
		{ "code", EditError_Name( error.code ) },
		{ "message", idJson::FromUTF8( error.message ) },
	} );

	if ( !error.file.empty() ) {
		json.Set( "file", idJson::FromUTF8( error.file ) );
	}
	if ( error.line ) {
		json.Set( "line", error.line );
	}
	if ( !error.hint.empty() ) {
		json.Set( "hint", idJson::FromUTF8( error.hint ) );
	}
	if ( !error.details.IsNull() ) {
		json.Set( "details", error.details );
	}
	return json;
}
