// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <set>
#include <span>
#include <vector>

#include "EditorGeometry.h"

/*
==============================================================================

    What is selected

    Entities, and brushes and patches of the world. Those of another entity
    are selected with it. Or faces, the sides of any brush and whole patches:
    never together with the others, they are for other tools. It belongs to the
    window and not to the document, so it is neither saved nor undone, but it
    follows what happens there.

==============================================================================
*/

struct editorItem_t {
	int id = -1;        // of the entity
	int primitive = -1; // of the world, -1 is a whole entity
	int side = -1;      // a face of any entity, 0 is the one of a patch

	bool IsFace() const { return side >= 0; }
	bool IsPrimitive() const { return primitive >= 0 && !IsFace(); }
	bool IsEntity() const { return primitive < 0; }

	bool operator==( const editorItem_t & ) const = default;
	auto operator<=>( const editorItem_t & ) const = default;
};

class idEditorSelection {
public:
	bool IsEmpty() const { return items.empty(); }
	int Num() const { return static_cast<int>( items.size() ); }
	bool Contains( editorItem_t item ) const { return known.contains( item ); }

	// in the order in which they were selected, each of them once
	const std::vector<editorItem_t> &Items() const { return items; }
	// the last one, which the inspector shows. Not if it is empty
	editorItem_t Active() const { return items.back(); }

	std::vector<int> Entities() const;   // ids
	std::vector<int> Primitives() const; // of the world, going up
	bool HasFaces() const { return !IsEmpty() && items.front().IsFace(); }

	void Clear() { Set( {} ); }
	void Set( std::span<const editorItem_t> wanted );
	// Faces take the place of other things, and the other way round
	void Add( std::span<const editorItem_t> more );
	void Remove( std::span<const editorItem_t> less );
	void Toggle( editorItem_t item );

	// Forget what is gone, and find brushes where they are now
	void Follow( const editorChanges_t &changes );

	// another number is another selection
	int Revision() const { return revision; }

private:
	std::vector<editorItem_t> items;
	std::set<editorItem_t>    known; // the same ones
	int                       revision = 0;
};
