// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../idlib/Json.h"

/*
==============================================================================

    The state of an entity as JSON

    What a program sees that controls the game, and what the text dumps of the
    simulation are made of. Floats keep all their bits.

==============================================================================
*/

// Its name, class, place and health: enough to pick one of many
idJson EntityState_Summary( idEntity *entity );

// Everything about it that is cheap to get, with parts that only a light, a
// mover, a character or the player has
idJson EntityState_ToJson( idEntity *entity );

// An articulated figure has many bodies
idJson EntityState_Physics( const idPhysics *physics );
