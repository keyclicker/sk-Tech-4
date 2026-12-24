// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdio>
#include <string>

#include "../edit/EditSession.h"

/*
==============================================================================

    What sk4 writes

    One JSON object per answer, or text for a person: the result on stdout,
    warnings and an error on stderr.

==============================================================================
*/

enum toolExit_t {
	TOOL_DONE = 0,
	TOOL_FAILED = 1,
	TOOL_CALLED_WRONG = 2,
	TOOL_ENGINE_BROKE = 3
};

toolExit_t ExitCode( const editAnswer_t &answer );

// A value as lines of text
std::string ToText( const idJson &value );

class idToolOutput {
public:
	idToolOutput( FILE *out, bool isJson ) : out( out ), isJson( isJson ) {}

	// `member` is the part of a result that a person wants to see
	void Write( const editAnswer_t &answer, std::string_view member = "" );

	// what a crash of the engine answers
	void PrepareForCrash();

private:
	FILE       *out;
	bool        isJson;
	std::string crashAnswer;
};
