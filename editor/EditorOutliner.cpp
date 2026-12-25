// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <map>

#include "EditorOutliner.h"

static std::string LowerCase( std::string text ) {
	for ( char &c : text ) {
		c = idStr::ToLower( c );
	}
	return text;
}

// False if they are the same as before, which they are in most drags
bool idEditorOutliner::ReadEntities( const idEditorLevel &from ) {
	const idEditMap               &map = from.Map();
	const std::vector<std::string> addresses = map.Addresses();

	std::vector<entity_t> now;
	now.reserve( addresses.size() );
	for ( int i = 1; i < map.NumEntities(); i++ ) {
		now.push_back( { Latin1ToUTF8( addresses[i] ),
			Latin1ToUTF8( map.ClassName( i ) ), { map.IdOf( i ) } } );
	}
	level = from.Revision();
	if ( now == entities ) {
		return false;
	}
	entities = std::move( now );
	return true;
}

/*
================
idEditorOutliner::MakeRows

A search that fits to a class shows all of it
================
*/
void idEditorOutliner::MakeRows() {
	const std::string wanted = LowerCase( search );

	std::map<std::string, std::vector<row_t>> classes;
	for ( const entity_t &entity : entities ) {
		if ( LowerCase( entity.name ).contains( wanted )
			|| LowerCase( entity.className ).contains( wanted ) ) {
			classes[entity.className].push_back(
				{ .text = entity.name, .item = entity.item } );
		}
	}

	rows.clear();
	std::vector<int> depths;
	std::vector<int> heads;
	for ( auto &[className, found] : classes ) {
		std::ranges::sort( found, []( const row_t &a, const row_t &b ) {
			return idStr::IcmpNoColor( a.text.c_str(), b.text.c_str() ) < 0;
		} );
		heads.push_back( static_cast<int>( rows.size() ) );
		rows.push_back( { .text = className.empty() ? "no class" : className,
			.value = std::to_string( found.size() ),
			.first = heads.back() + 1,
			.num = static_cast<int>( found.size() ) } );
		depths.push_back( 0 );
		rows.append_range( found );
		depths.resize( rows.size(), 1 );
	}

	outline = {};
	outline.SetDepths( std::move( depths ) );
	for ( const int head : heads ) {
		outline.SetOpen(
			head, !wanted.empty() || open.contains( rows[head].text ) );
	}
	searched = search;
}

// of what is active, and make it one that can be seen
int idEditorOutliner::FindRow( const idEditorSelection &selection ) {
	if ( selection.IsEmpty() || selection.Active().IsPrimitive() ) {
		return -1;
	}
	const auto found =
		std::ranges::find( rows, selection.Active(), &row_t::item );
	if ( found == rows.end() ) {
		return -1;
	}
	const int item = static_cast<int>( found - rows.begin() );

	// and it stays open when the level changes
	int head = item;
	while ( rows[head].num == 0 ) {
		head--;
	}
	open.insert( rows[head].text );
	outline.Reveal( item );
	return outline.RowOf( item );
}

/*
================
idEditorOutliner::Choose

A class is all of its entities. Ctrl adds or takes away, shift takes all from
the last click to this one
================
*/
idEditorOutliner::choice_t idEditorOutliner::Choose(
	const kitListEvent_t &event, const idEditorSelection &selection ) {
	const auto addRow = [&]( int row, std::vector<editorItem_t> &items ) {
		const row_t &chosen = rows[outline.ItemOf( row )];
		if ( chosen.num == 0 ) {
			items.push_back( chosen.item );
		}
		for ( int i = 0; i < chosen.num; i++ ) {
			items.push_back( rows[chosen.first + i].item );
		}
	};

	std::vector<editorItem_t> items;
	if ( event.modifiers & KIT_SHIFT ) {
		const int last = outline.NumRows() - 1;
		const int from = std::clamp( anchor, 0, last );
		for ( int row = std::min( from, event.row );
			row <= std::max( from, event.row ); row++ ) {
			addRow( row, items );
		}
	} else {
		anchor = event.row;
		addRow( event.row, items );
	}

	idEditorSelection wanted;
	if ( event.modifiers & KIT_CTRL ) {
		wanted = selection;
		if ( std::ranges::all_of( items, [&]( const editorItem_t &item ) {
				 return selection.Contains( item );
			 } ) ) {
			wanted.Remove( items );
			return { wanted.Items() };
		}
	}
	wanted.Add( items );
	return { wanted.Items(), event.type == kitListEvent_t::OPEN };
}

std::optional<idEditorOutliner::choice_t> idEditorOutliner::Describe(
	idKit &ui, const idEditorLevel &from, const idEditorSelection &selection ) {
	const idKitItem page = ui.Column( { .width = KitGrow(),
		.height = KitGrow(),
		.padding = KitEdges( ui.Theme().gap ),
		.gap = ui.Theme().gap } );
	page->look = kitLook_t::PANEL;

	KitTextField( ui, "Search", search,
		{ .hint = "Name or class", .live = true },
		{ .width = KitGrow(), .icon = kitIcon_t::SEARCH } );
	const bool isOther = level != from.Revision() && ReadEntities( from );
	if ( isOther || search != searched ) {
		MakeRows();
	}

	int reveal = -1;
	if ( selected != selection.Revision() ) {
		selected = selection.Revision();
		reveal = FindRow( selection );
	}

	const kitListEvent_t event = KitList(
		ui, "Entities", outline.NumRows(),
		[&]( int row, idKitItem &item ) {
			const int    index = outline.ItemOf( row );
			const row_t &shown = rows[index];

			item->text = shown.text;
			item->depth = outline.Depth( index );
			if ( shown.num > 0 ) {
				item->Set( KIT_EXPANDABLE, true );
				item->Set( KIT_EXPANDED, outline.IsOpen( index ) );
				KitLabel( ui, shown.value, { .tone = kitTone_t::MUTED } );
			} else {
				item->Set( KIT_SELECTED, selection.Contains( shown.item ) );
			}
		},
		{}, reveal );

	if ( event.type == kitListEvent_t::NONE ) {
		return std::nullopt;
	}
	const int    index = outline.ItemOf( event.row );
	const row_t &row = rows[index];
	if ( event.type == kitListEvent_t::TOGGLE ) {
		outline.Toggle( index );
		if ( outline.IsOpen( index ) ) {
			open.insert( row.text );
		} else {
			open.erase( row.text );
		}
		return std::nullopt;
	}
	return Choose( event, selection );
}
