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

// The game or a compiler can't do what the map says, or stops with an error.
// The others are only suspicious: maps that shipped have dozens of them
bool EditFinding_IsError( const editFinding_t &finding );

// true if there is an entityDef with the name
using editClassTest_t = std::function<bool( std::string_view )>;
// true if there is a material with the name, or an image that does for one
using editMaterialTest_t = std::function<bool( const std::string & )>;

// Classes and materials are not checked without a test for them. The codes:
//   no-world        entity 0 is not a worldspawn, or another one is
//   no-class        an entity without a classname
//   unknown-class   no entityDef has the name
//   duplicate-name  the game stops with an error
//   duplicate-key   the last one counts
//   no-material     neither a decl nor an image, once for each name
//   dead-target     a key names an entity that isn't there
//   bad-plane       a plane without a normal
//   duplicate-side  two sides on one plane
//   unused-side     a side that the others cut off completely
//   open-brush      a side is missing
//   empty-brush     nothing is inside
//   bad-patch       an even number of rows or columns, or less than 3
// Whoever has the assets of the game adds one more:
//   missing-asset   what a key or a material uses isn't there
std::vector<editFinding_t> EditMap_Check( const idEditMap &map,
	const editClassTest_t                                 &isClass = {},
	const editMaterialTest_t                              &isMaterial = {} );
