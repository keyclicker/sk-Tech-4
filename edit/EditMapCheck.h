// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

class idEditMap;

/*
==============================================================================

    Mistakes in a map

    What a level designer would like to hear before the compiler or the game
    stumbles over it. Nothing is changed.

==============================================================================
*/

struct editFinding_t {
	std::string code; // for programs, "dead-target"
	std::string message;

	// -1 if it isn't about one
	int entity = -1;
	int primitive = -1;
	int side = -1;

	int line = 0; // where the entity or the primitive starts
};

// true if there is an entityDef with the name
using editClassTest_t = std::function<bool( std::string_view )>;

// Classes are not checked without a test for them. The codes:
//   no-world        entity 0 is not a worldspawn, or another one is
//   no-class        an entity without a classname
//   unknown-class   no entityDef has the name
//   duplicate-name  the game stops with an error
//   duplicate-key   the last one counts
//   dead-target     a key names an entity that isn't there
std::vector<editFinding_t> EditMap_Check(
	const idEditMap &map, const editClassTest_t &isClass = {} );
