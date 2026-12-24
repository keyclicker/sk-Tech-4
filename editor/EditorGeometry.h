// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "../edit/EditMap.h"

/*
==============================================================================

    The shapes of a map

    What brushes and patches look like: polygons with texture coordinates,
    edges, bounds. Everything that is drawn or hit by a ray starts here, and it
    is made of the document alone.

    A shape is never changed. Update compares the map with what it was, and
    whatever has the same text keeps its shape, so another one can tell by the
    pointer whether something is new.

==============================================================================
*/

struct editorVertex_t {
	idVec3 xyz;
	idVec3 normal;
	idVec2 st;
};

// a side of a brush, or a patch. Triangles with their front as the engine wants
struct editorSurface_t {
	int                         material; // see idEditorGeometry::Material
	std::vector<editorVertex_t> vertexes;
	std::vector<int>            indexes;
};

// In the space of its entity, as the file has it
struct editorShape_t {
	size_t                       hash = 0;
	bool                         isPatch = false;
	idBounds                     bounds;
	std::vector<editorSurface_t> surfaces; // of a brush: one for each side
	std::vector<idVec3>          edges;    // two points for each
};

using editorShapePtr_t = std::shared_ptr<const editorShape_t>;

// Where a shape is: the entity and its brush or patch. As long as nothing
// comes or goes
struct editorPlace_t {
	int entity = -1;
	int primitive = -1;

	bool operator==( const editorPlace_t & ) const = default;
	auto operator<=>( const editorPlace_t & ) const = default;
};

struct editorEntity_t {
	int    id = -1;  // of the document
	size_t hash = 0; // of all its text

	idVec3 origin;
	idMat3 axis; // of its brushes, in rows

	std::vector<editorShapePtr_t> shapes; // brushes and patches in order

	idVec3 ToWorld( const idVec3 &point ) const {
		return point * axis + origin;
	}
	idVec3 ToLocal( const idVec3 &point ) const {
		return ( point - origin ) * axis.Transpose();
	}
	idBounds Bounds() const; // of the shapes in the world
};

// What an update has found
struct editorChanges_t {
	std::vector<int> changed; // ids of entities that are new or not the same
	std::vector<int> removed; // ids

	// The brushes of an entity have other places now: those from `first` on,
	// `removed` of them are gone and `added` are new
	struct shift_t {
		int entityId;
		int first;
		int removed;
		int added;
	};
	std::vector<shift_t> shifts;

	bool IsEmpty() const { return changed.empty() && removed.empty(); }
};

class idEditorGeometry {
public:
	// Look at the map again. Null is no map
	editorChanges_t Update( const idEditMap *map );

	// in the order of the map, so the index of an entity is the same
	std::span<const editorEntity_t> Entities() const { return entities; }
	int IndexOf( int id ) const; // -1 if it is gone

	const editorShape_t &Shape( editorPlace_t place ) const {
		return *entities[place.entity].shapes[place.primitive];
	}

	// Names of materials have numbers that stay
	const std::string &Material( int number ) const {
		return materials[number];
	}
	int NumMaterials() const { return static_cast<int>( materials.size() ); }

private:
	std::vector<editorEntity_t>          entities;
	std::unordered_map<int, int>         indexes; // of ids
	std::vector<std::string>             materials;
	std::unordered_map<std::string, int> materialNumbers;

	int MaterialNumber( const std::string &name );
	editorEntity_t Read(
		const idEditMap &map, int entity, const editorEntity_t *old );
	editorShapePtr_t MakeShape(
		const idEditMap &map, int entity, int primitive, size_t hash );
	void AddBrush(
		editorShape_t &shape, const editBrush_t &brush, const idVec3 &origin );
	void AddPatch( editorShape_t &shape, const editPatch_t &patch );
};
