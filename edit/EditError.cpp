// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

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
	{ "ambiguous", "the name belongs to more than one" },
	{ "invalid-file", "the content of a file is damaged" },
	{ "file-error", "the system can't read or write a file" },
	{ "no-data", "the operation needs game data, and nobody said where it is" },
	{ "no-project", "the operation needs a project, and there is none" },
	{ "not-supported", "this build can't do it" },
	{ "no-game", "the operation needs a running game, and there is none" },
	{ "no-gpu", "nothing can be drawn on this machine" },
	{ "game-failed", "the game reported an error, crashed or ended" },
	{ "preview-failed",
		"the program that draws assets gave up, crashed or ended" },
	{ "map-leaks", "the outside of the map can get in, see `details`" },
	{ "timeout", "it took longer than it may" },
	{ "check-failed", "the game is not in the state that was asked for" },
	{ "tests-failed", "a test of the project failed" },
	{ "changed-on-disk", "somebody else wrote the file since it was read" },
	{ "nothing-to-undo", "there is no step to undo or redo" },
	{ "step-blocked", "a step can't be undone or redone before another one" },
	{ "batch-failed",
		"a line of an atomic batch failed, so nothing was written" },

	{ "engine-error", "the engine gave up on the operation, others may work" },
	{ "engine-broken", "the engine crashed or can't go on, sk4 ends" },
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
EditWarning_FromEngine
================
*/
editWarning_t EditWarning_FromEngine( std::string_view text ) {
	std::string message( text );
	message.resize( strlen( idStr::RemoveColors( message.data() ) ) );
	message.erase( message.find_last_not_of( '\n' ) + 1 );

	const std::string_view begin = "file ";
	const std::string_view middle = ", line ";
	const size_t           comma = message.find( middle );
	if ( !message.starts_with( begin ) || comma == std::string::npos ) {
		return { message };
	}

	int         line = 0;
	const char *number = message.data() + comma + middle.size();
	const char *end = message.data() + message.size();
	const auto  read = std::from_chars( number, end, line );

	const std::string_view rest( read.ptr, end );
	if ( read.ptr == number || !rest.starts_with( ": " ) ) {
		return { message };
	}
	return { std::string( rest.substr( 2 ) ),
		message.substr( begin.size(), comma - begin.size() ), line };
}

editError_t EditError_FromEngine(
	editErrorCode_t code, std::string_view text ) {
	const editWarning_t warning = EditWarning_FromEngine( text );

	return { code, warning.message, warning.file, warning.line };
}

/*
================
AddPlace
================
*/
static void AddPlace( idJson &json, const std::string &file, int line ) {
	if ( !file.empty() ) {
		json.Set( "file", idJson::FromUTF8( file ) );
	}
	if ( line ) {
		json.Set( "line", line );
	}
}

// Engine text may have a path in it, and that is UTF-8. FromUTF8 takes both

idJson EditWarning_ToJson( const editWarning_t &warning ) {
	idJson json = idJson::Object( {
		{ "message", idJson::FromUTF8( warning.message ) },
	} );

	AddPlace( json, warning.file, warning.line );
	return json;
}

idJson EditError_ToJson( const editError_t &error ) {
	idJson json = idJson::Object( {
		{ "code", EditError_Name( error.code ) },
		{ "message", idJson::FromUTF8( error.message ) },
	} );

	AddPlace( json, error.file, error.line );
	if ( error.column ) {
		json.Set( "column", error.column );
	}
	if ( !error.hint.empty() ) {
		json.Set( "hint", idJson::FromUTF8( error.hint ) );
	}
	if ( !error.details.IsNull() ) {
		json.Set( "details", error.details );
	}
	return json;
}

/*
================
EditError_FromJson
================
*/
editError_t EditError_FromJson(
	const idJson &json, editErrorCode_t otherwise ) {
	const auto text = [&]( const char *name ) {
		const idJson *member = json.Find( name );
		return member && member->IsString() ? member->GetUTF8() : std::string();
	};

	// a message of the engine may begin with a place
	editError_t error = EditError_FromEngine( otherwise, text( "message" ) );

	const auto *info =
		std::ranges::find_if( errorCodes, [&]( const errorCodeInfo_t &code ) {
			return code.name == text( "code" );
		} );
	if ( info != std::end( errorCodes ) ) {
		error.code = static_cast<editErrorCode_t>( info - errorCodes );
	}

	error.hint = text( "hint" );
	if ( const idJson *details = json.Find( "details" ) ) {
		error.details = *details;
	}
	return error;
}
