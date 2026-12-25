// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "EditSession.h"

/*
==============================================================================

    The game as a program that we start

    An exit code alone proves nothing: a map that ends in an error drops the
    player to the menu, and the game goes on. So its output is read, too.

==============================================================================
*/

// The game with the data and the project of a session, `sktech4-headless` or
// another program beside sk4. What is added to the end wins
editResult_t<std::vector<std::string>> EditGame_Command(
	idEditSession &session, const char *program );

// What starts it on a map, which may be `game/a` as in the console or a file,
// `maps/game/a.map`
std::vector<std::string> EditGame_MapArguments( std::string_view map );

// true for a line that says nothing to anybody else
using editReadLine_t = std::function<bool( std::string_view line )>;

// Run it to its end, or for `timeout` seconds, 0 is for ever. Warnings go to
// the session, the first error fails it. Gives the `exitCode`
editResult_t<idJson> EditGame_Run( idEditSession &session,
	const std::vector<std::string> &command, double timeout,
	const editReadLine_t &readLine = {} );
