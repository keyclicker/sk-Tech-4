// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditDecls.h"
#include "EditOperation.h"

/*
==============================================================================

    An asset as a thing of a level

    A level has entities, so a model or a particle needs one that shows it,
    of a class that every game based on Doom 3 has.

==============================================================================
*/

struct editPlaced_t {
	std::string className;
	editKeys_t  keys;
};

// A door or a trigger has the shape of its brushes, and is nothing without
bool EditClass_NeedsBrushes(
	const idEditDecls &decls, std::string_view className );

// What stands for an asset of a kind, `model`, `entityDef` or `particle`
editResult_t<editPlaced_t> EditAsset_ToPlace(
	const idEditDecls &decls, std::string_view kind, const std::string &name );

// `asset.place`
void Asset_AddPlacement( idEditOperationTable &table );
