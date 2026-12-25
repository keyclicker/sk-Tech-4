// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <optional>
#include <span>

#include "EditDocument.h"
#include "EditMapParser.h"
#include "EditPrimitive.h"
#include "EditTransform.h"

/*
==============================================================================

    A .map that is edited

    The text is the map. Entities, keys and primitives are ranges of it, so
    what nobody touches keeps its bytes, and undo is exact. After a change
    only the text around it is parsed again.

    idMapFile reads the same files for the game and the compilers, and gets
    the same values. This class differs where that one loses something: a key
    that is there twice is there twice, and the keys of worldspawn that change
    the map while it loads (removeEntities, overrideMaterial, moveFuncGroups,
    forceEntityNames) change nothing here.

    Entities and primitives have an index, valid until the next change that
    adds or removes one. Entity 0 is the world. A function fails with
    EDIT_NOT_FOUND for an index that isn't there, and changes nothing if it
    fails.

    To remember an entity for longer, take its id. It stays the same while the
    document is open, whatever is changed, undone and redone, and no other
    entity ever gets it. A name does not do: entities can be without one, and
    two can have the same.

==============================================================================
*/

// a key that names an entity
struct editMention_t {
	int         entity;
	std::string key;

	bool operator==( const editMention_t & ) const = default;
};

struct editRename_t {
	int numReferences = 0; // that follow the entity to its new name

	// Values that are the old name, in keys that need not name an entity, or
	// kept because another entity has the old name as well. Scripts can name
	// it too, they aren't in the map
	std::vector<editMention_t> kept;
};

class idEditMap final : public idEditDocument {
public:
	// a file, bytes that belong to none yet, and a map with an empty world
	static editResult_t<std::unique_ptr<idEditMap>> Load(
		const std::string &path );
	static editResult_t<std::unique_ptr<idEditMap>> FromBytes(
		std::string bytes, const std::string &name = {} );
	static std::unique_ptr<idEditMap> New();

	// before version 2 materials have no "textures/" in front
	float Version() const { return version; }

	//
	// Looking
	//

	int NumEntities() const { return static_cast<int>( entities.size() ); }
	int NumPrimitives( int entity ) const;
	bool IsPatch( int entity, int primitive ) const;

	// The value that counts, the last one. White space at its end is gone, as
	// for the game. Empty if there is no such key
	std::string_view Value( int entity, std::string_view key ) const;
	bool HasKey( int entity, std::string_view key ) const;
	// all of them in the order of the file
	editKeys_t Keys( int entity ) const;

	std::string_view ClassName( int entity ) const;
	std::string_view NameOf( int entity ) const;
	// all entities with the name: none, one or several
	std::vector<int> Find( std::string_view name ) const;

	int IdOf( int entity ) const; // -1 if there is no such entity
	int IndexOf( int id ) const;  // -1 if the entity is gone

	// How people and programs write an entity: by its name if that is unique,
	// else as #<index>. Resolve fails with EDIT_NOT_FOUND, or with
	// EDIT_AMBIGUOUS for a name that several have
	std::string Address( int entity ) const;
	// of all entities. One by one takes a look at each name for each of them
	std::vector<std::string> Addresses() const;
	editResult_t<int> Resolve( std::string_view address ) const;

	// What the points of patches are relative to. Zero for the world
	idVec3 Origin( int entity ) const;
	// From the space of its brushes and patches into the world: the origin,
	// and the "rotation" of an entity that has one
	idEditTransform ToWorld( int entity ) const;

	// as the engine reads them, relative to the origin of the entity
	editResult_t<editBrush_t> Brush( int entity, int primitive ) const;
	editResult_t<editPatch_t> Patch( int entity, int primitive ) const;

	// the text of an entity or a primitive
	std::string_view EntityText( int entity ) const;
	std::string_view PrimitiveText( int entity, int primitive ) const;

	editPlace_t PlaceOf( int entity, int primitive = -1 ) const;
	// The first and the last entity that a range of the text touches, to find
	// out what a listener is told. {0, -1} if there is none
	std::pair<int, int> EntitiesIn( size_t begin, size_t end ) const;

	//
	// Keys
	//

	// Add a key or change its value. This is only text: "origin" moves the
	// brushes of an entity and not its patches, "name" loses its references
	editResult_t<void> SetKey(
		int entity, std::string_view key, std::string_view value );
	// every key with that name
	editResult_t<void> RemoveKey( int entity, std::string_view key );
	editResult_t<void> RenameKey(
		int entity, std::string_view from, std::string_view to );

	//
	// Entities
	//

	// At the end of the map, with the name of the keys or a free one. Returns
	// the index
	editResult_t<int> CreateEntity(
		std::string_view className, const editKeys_t &keys = {} );
	editResult_t<void> DeleteEntities( std::span<const int> which );
	// Copies have free names, and references among them stay among them.
	// Returns the index of the first, the others follow
	editResult_t<int> DuplicateEntities( std::span<const int> which );
	// Change the name and the keys of all entities that refer to it. A model
	// of brushes that has the name of the entity gets the new one
	editResult_t<editRename_t> RenameEntity(
		int entity, std::string_view name );
	// <classname>_<number>, the way id's editor counts
	std::string FreeName( std::string_view className ) const;

	//
	// Primitives, as text
	//

	// Text is one brush or patch from brace to brace, in any format of a map.
	// Add puts it behind the others and returns its index. An entity that
	// gets its first primitive and has no model gets one: its name
	editResult_t<int> AddPrimitives(
		int entity, std::span<const std::string> texts );
	editResult_t<void> ReplacePrimitive(
		int entity, int primitive, std::string_view text );
	editResult_t<void> RemovePrimitives(
		int entity, std::span<const int> which );

	//
	// Geometry. Transformations are in the world, brushes and patches given
	// as values are relative to the origin, as Brush and Patch return them
	//

	// Fails if the brush isn't closed or the patch has a wrong size
	editResult_t<int> AddBrush( int entity, const editBrush_t &brush );
	editResult_t<int> AddPatch( int entity, const editPatch_t &patch );

	// They stay where they are in the world. They come behind the others, the
	// index of the first is returned
	editResult_t<int> MovePrimitives(
		int from, std::span<const int> which, int to );

	// Textures are locked, so they go with the brush, or they stay where they
	// are in the world. Patches always take theirs along. The brushes from
	// before Doom 3 have no texture matrix and can't be locked: this fails
	// with EDIT_NOT_SUPPORTED
	editResult_t<void> TransformPrimitives( int entity,
		std::span<const int> which, const idEditTransform &transform,
		bool lockTextures = true );

	// Whole entities. The origin moves, and so do light_origin and curves. An
	// entity without brushes, or with a "rotation", is turned by its keys,
	// one with brushes turns those, and "angle" and "movedir" as the
	// direction it moves in. What has no brushes is not made larger or
	// mirrored, it only gets another place
	editResult_t<void> TransformEntities( std::span<const int> which,
		const idEditTransform &transform, bool lockTextures = true );

	// The point it turns around. Brushes stay where they are in the world
	editResult_t<void> SetOrigin( int entity, const idVec3 &origin );

	// Side -1 is all of them, for a patch it is the only choice
	editResult_t<void> SetMaterial(
		int entity, int primitive, int side, std::string_view material );
	// see idMapBrushSide::GetTextureVectors
	editResult_t<void> SetTexture(
		int entity, int primitive, int side, const idVec3 texture[2] );

	// Make it what Brush or Patch has returned, with changes. Only numbers and
	// names that are others now are written, unless the file has no place for
	// them: then the text is a new one
	editResult_t<void> SetBrush(
		int entity, int primitive, const editBrush_t &brush );
	editResult_t<void> SetPatch(
		int entity, int primitive, const editPatch_t &patch );

protected:
	editResult_t<void> Parse( const editHunks_t &hunks ) override;
	const editIds_t *Ids() const override { return &ids; }
	void RestoreIds( const editIds_t &old ) override { ids = old; }

private:
	float                    version = 2.0f;
	std::vector<mapEntity_t> entities;
	editIds_t                ids; // of the entities
	int                      nextId = 0;

	std::string_view Bytes() const { return text.Bytes(); }
	const mapKey_t *FindKey( int entity, std::string_view key ) const;
	// a range inside of an entity
	std::string_view In( int entity, const mapRange_t &range ) const;
	size_t PrimitiveOffset( int entity, int primitive ) const {
		return entities[entity].range.begin
			+ entities[entity].primitives[primitive].range.begin;
	}
	std::string MaterialName( std::string_view token ) const;

	editResult_t<void> CheckEntity( int entity ) const;
	editResult_t<void> CheckPrimitive( int entity, int primitive ) const;
	editResult_t<void> CheckPrimitiveText( std::string_view text ) const;
	// read what is known to be fine
	mapPrimitiveBody_t Body( std::string_view text ) const;

	editHunk_t Hunk( size_t begin, size_t end, std::string inserted ) const;
	editHunk_t InsertLinesAfter( size_t offset, std::string lines ) const;
	editHunk_t InsertLinesBefore( size_t offset, std::string lines ) const;
	editHunk_t RemoveBlock( const mapRange_t &range ) const;
	// where the brushes of an entity are, without the origin
	idMat3 Axis( int entity ) const;
	editResult_t<std::string> MaterialToken( std::string_view material ) const;
	// as the file has them, if it can
	editResult_t<void> PrepareBrush(
		editBrush_t &brush, bool checkPlanes ) const;
	editResult_t<void> PreparePatch(
		editPatch_t &patch, const idVec3 &origin ) const;

	// The pieces of a larger change
	void NumberHunk( size_t begin, const mapNumber_t &old, float number,
		editHunks_t &hunks ) const;
	editResult_t<void> TransformHunks( int entity, int primitive,
		const editPlacement_t &placement, editHunks_t &hunks ) const;
	void AddPrimitiveHunks( int entity, std::span<const std::string> texts,
		editHunks_t &hunks ) const;
	void SetKeyHunk( int entity, std::string_view key, std::string_view value,
		editHunks_t &hunks ) const;
	void RemoveKeyHunks(
		int entity, std::string_view key, editHunks_t &hunks ) const;
	void TurnHunks( int entity, const idEditTransform &transform,
		editHunks_t &hunks ) const;
	editResult_t<void> ChangeUnsorted( editHunks_t hunks );

	editHunk_t AddKeyHunk(
		int entity, std::string_view key, std::string_view value ) const;
	editHunk_t SetTokenHunk(
		int entity, const mapRange_t &token, std::string_view value ) const;
	std::string PrimitiveComment( int primitive ) const;
};
