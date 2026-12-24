// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "EditOperation.h"
#include "EditResult.h"

/*
==============================================================================

    A condition on a running game

    `door.state` of the entity `door_1` is `open`. A property is a path into
    what `game.get` shows of an entity, or into `game.state` if the condition
    names no entity.

==============================================================================
*/

// A noun that has conditions adds these parameters to its own
std::vector<editParm_t> WithConditionParms( std::vector<editParm_t> parms );

struct editFinding_t {
	bool        holds;
	std::string text;  // "door.state" of "door_1" is "closed", not "open"
	idJson      value; // of the property, null without one
};

// An error if there is no such entity or property, unless the condition is
// about that
editResult_t<editFinding_t> CheckGame(
	idEditSession &session, const idEditParms &parms );

// The part of a value that a path names: `door.state`, `origin.z`, `ammo.0`
const idJson *FindProperty( const idJson &json, std::string_view path );
