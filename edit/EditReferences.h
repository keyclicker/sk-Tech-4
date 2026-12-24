// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

/*
==============================================================================

    Keys whose value is the name of an entity

    Nothing in the data says which they are: the editor_var texts of the
    entityDefs are prose. The game code and the scripts of the game look the
    name up, so this is a list of what they look up.

    The game takes every key that begins with "target" for a target, and so do
    we. Names of models are here too: brushes of an entity are a model with
    the name of the entity, and another entity can use it.

==============================================================================
*/

// text without regard to case, as names and keys are compared by the engine
bool EditText_Equal( std::string_view a, std::string_view b );

bool EditKey_IsReference( std::string_view key );
// "model" and "clipmodel", which name a file more often than an entity
bool EditKey_IsModel( std::string_view key );
