// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <span>
#include <string>

#include "EditMap.h"

/*
==============================================================================

    Changes of a map that are made of several

    What a person means by setting a key or by a brush at a place, for the
    operations and the editor. Unlike a function of idEditMap, one that fails
    can leave a part of its work: call it inside of an idEditStep.

==============================================================================
*/

// "name" takes the references along, see idEditMap::RenameEntity, and "origin"
// leaves brushes and patches where they are. Any other key is only text. Says
// what a new name did, nothing without one
editResult_t<editRename_t> EditMap_SetKeys(
	idEditMap &map, int entity, const editKeys_t &keys );
// Brushes and patches stay where they are if "origin" goes
editResult_t<void> EditMap_RemoveKeys(
	idEditMap &map, int entity, std::span<const std::string> keys );

// These are in the world, wherever the origin of the entity is. The index of
// the new brush or patch is returned
editResult_t<int> EditMap_AddBrushInWorld(
	idEditMap &map, int entity, const editBrush_t &brush );
editResult_t<int> EditMap_AddPatchInWorld(
	idEditMap &map, int entity, const editPatch_t &patch );
