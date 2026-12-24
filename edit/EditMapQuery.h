// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "EditMap.h"

/*
==============================================================================

    Questions about a map

    What a list, a filter or a selection needs. Places are in the world here,
    wherever the origin of an entity is. Nothing is changed.

==============================================================================
*/

// All that is given has to fit. Texts are patterns, see EditFiles_Matches
struct editEntityQuery_t {
	std::optional<std::string> className;
	std::optional<std::string> name;
	std::optional<std::string> key;   // that the entity has, no pattern
	std::optional<std::string> value; // of the key, or of any
	std::optional<idBounds>    box;   // that the entity touches
};

struct editPrimitiveQuery_t {
	int                        entity = -1; // -1 is all of them
	std::optional<std::string> material;    // of a side
	std::optional<idBounds>    box;
};

// an entity and an index in it
using editPrimitiveId_t = std::pair<int, int>;

// in the order of the file
std::vector<int> EditMap_FindEntities(
	const idEditMap &map, const editEntityQuery_t &query );
std::vector<editPrimitiveId_t> EditMap_FindPrimitives(
	const idEditMap &map, const editPrimitiveQuery_t &query );

// Keys that name an entity and have this name. A name that several entities
// have is found as well
std::vector<editMention_t> EditMap_FindReferences(
	const idEditMap &map, std::string_view name );

// Without the texture coordinates, those are for the space of the entity
editResult_t<editBrush_t> EditMap_BrushInWorld(
	const idEditMap &map, int entity, int primitive );
editResult_t<editPatch_t> EditMap_PatchInWorld(
	const idEditMap &map, int entity, int primitive );

// The corners of a brush, the control points of a patch. Cleared if nothing
// is left of a brush
idBounds EditMap_PrimitiveBounds(
	const idEditMap &map, int entity, int primitive );
// Of its brushes and patches, or the origin. Nobody knows the size of a model
idBounds EditMap_EntityBounds( const idEditMap &map, int entity );
// each of them once, in the order of the sides
std::vector<std::string> EditMap_Materials(
	const idEditMap &map, int entity, int primitive );
