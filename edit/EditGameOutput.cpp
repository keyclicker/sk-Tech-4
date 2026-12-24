// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGameOutput.h"

/*
================
idEditGameOutput::ReadLine
================
*/
void idEditGameOutput::ReadLine( std::string_view line ) {
	constexpr std::string_view warningMark = "WARNING: ";

	// the last one is that of a sanitizer
	constexpr std::string_view errorMarks[] = {
		"ERROR: ", "Sys_Error: ", "SUMMARY: "
	};

	// the end of all that a crash prints
	if ( isInStack ) {
		stack.Append( idJson::FromUTF8( line ) );
		return;
	}
	if ( line == "callstack:" ) {
		isInStack = true;
		return;
	}

	if ( line.starts_with( warningMark ) ) {
		line.remove_prefix( warningMark.size() );
		if ( !std::ranges::contains( warnings, line ) ) {
			warnings.emplace_back( line );
		}
		return;
	}

	// the first one is the reason for the others
	if ( !error.empty() ) {
		return;
	}

	// the menu waits for the player after this one
	if ( line.starts_with( "Can't find map " ) ) {
		error = line;
	}
	for ( const std::string_view mark : errorMarks ) {
		if ( line.starts_with( mark ) ) {
			error = line.substr( mark.size() );
		}
	}
}

void idEditGameOutput::ReadFile( const std::filesystem::path &log ) {
	std::ifstream file( log, std::ios::binary );

	for ( std::string line; std::getline( file, line ); ) {
		ReadLine( line );
	}
}

/*
================
idEditGameOutput::Explain
================
*/
std::optional<editError_t> idEditGameOutput::Explain(
	const sysProcessResult_t &result ) const {
	if ( result.end == PROCESS_NOT_STARTED ) {
		return editError_t{ .code = EDIT_FILE_ERROR,
			.message = "can't start the game: " + result.error };
	}

	const bool hasStack = !stack.GetArray().empty();
	idJson     details = idJson::Object();
	if ( hasStack ) {
		details.Set( "stack", stack );
	}

	if ( result.end == PROCESS_TIMED_OUT ) {
		editError_t failure = { .code = EDIT_TIMEOUT,
			.message = "the game was still running when the time was up" };
		if ( hasStack ) {
			failure.details = details;
		}
		return failure;
	}
	if ( result.end == PROCESS_CRASHED ) {
		details.Set( "signal", result.code );
		return editError_t{ .code = EDIT_GAME_FAILED,
			.message = "the game crashed: " + result.error
				+ ( error.empty() ? "" : ", after \"" + error + "\"" ),
			.hint = hasStack ? "`addr2line -Cfe <file> <+offset>` tells the "
							   "function and the line of a place in `stack`"
							 : "",
			.details = details };
	}

	details.Set( "exitCode", result.code );
	if ( result.code || !error.empty() ) {
		editError_t failure = EditError_FromEngine( EDIT_GAME_FAILED,
			error.empty() ? "the game ended with an error" : error );
		failure.details = details;
		return failure;
	}
	return std::nullopt;
}
