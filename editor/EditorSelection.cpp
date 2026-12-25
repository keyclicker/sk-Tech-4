// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditorSelection.h"

std::vector<int> idEditorSelection::Entities() const {
	std::vector<int> ids;
	for ( const editorItem_t &item : items ) {
		if ( item.IsEntity() ) {
			ids.push_back( item.id );
		}
	}
	return ids;
}

std::vector<int> idEditorSelection::Primitives() const {
	std::vector<int> indexes;
	for ( const editorItem_t &item : known ) {
		if ( item.IsPrimitive() ) {
			indexes.push_back( item.primitive );
		}
	}
	return indexes;
}

void idEditorSelection::Set( std::span<const editorItem_t> wanted ) {
	if ( std::ranges::equal( items, wanted ) ) {
		return;
	}
	const std::vector<editorItem_t> copy( wanted.begin(), wanted.end() );
	items.clear();
	known.clear();
	revision++;
	Add( copy );
}

void idEditorSelection::Add( std::span<const editorItem_t> more ) {
	if ( !more.empty() && !IsEmpty() && more.front().IsFace() != HasFaces() ) {
		items.clear();
		known.clear();
	}
	for ( const editorItem_t &item : more ) {
		if ( known.insert( item ).second ) {
			items.push_back( item );
			revision++;
		}
	}
}

void idEditorSelection::Remove( std::span<const editorItem_t> less ) {
	size_t numGone = 0;
	for ( const editorItem_t &item : less ) {
		numGone += known.erase( item );
	}
	if ( numGone > 0 ) {
		std::erase_if( items,
			[&]( const editorItem_t &item ) { return !Contains( item ); } );
		revision++;
	}
}

void idEditorSelection::Toggle( editorItem_t item ) {
	const std::span<const editorItem_t> one( &item, 1 );
	if ( Contains( item ) ) {
		Remove( one );
	} else {
		Add( one );
	}
}

/*
================
idEditorSelection::Follow
================
*/
void idEditorSelection::Follow( const editorChanges_t &changes ) {
	const std::set<int> removed(
		changes.removed.begin(), changes.removed.end() );
	std::vector<editorItem_t> left;

	for ( editorItem_t item : items ) {
		bool isGone = removed.contains( item.id );

		for ( const editorChanges_t::shift_t &shift : changes.shifts ) {
			if ( item.IsEntity() || shift.entityId != item.id
				|| item.primitive < shift.first ) {
				continue;
			}
			if ( item.primitive < shift.first + shift.removed ) {
				isGone = true;
			} else {
				item.primitive += shift.added - shift.removed;
			}
		}
		if ( !isGone ) {
			left.push_back( item );
		}
	}
	Set( left );
}
