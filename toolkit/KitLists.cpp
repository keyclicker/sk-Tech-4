// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitLists.h"

#include "KitWidgetParts.h"

namespace {

// One description of a list
class idListWidget {
public:
	idListWidget( idKit &ui, idKitItem &list, int numRows,
		const kitDescribeRow_t &describe )
		: ui( ui ),
		  list( list ),
		  numRows( numRows ),
		  describe( describe ),
		  memory( ui.Memory( list.Id() ) ),
		  height( ui.Pixels( ui.Theme().rowHeight ) ) {}

	kitListEvent_t Describe();
	void Reveal( int row );

private:
	idKit                  &ui;
	idKitItem              &list;
	int                     numRows;
	const kitDescribeRow_t &describe;
	kitMemory_t            &memory;
	float                   height; // of a row, pixels
	kitListEvent_t          event;
	bool                    forMenu = false;

	void TakeKeys();
	void GoTo( int row, uint8_t modifiers );
	void AddSpace( int rows );
	void AddRow( int row );
	void TakeTreeKeys( const idKitItem &item, int row );
};

void idListWidget::GoTo( int row, uint8_t modifiers ) {
	row = std::clamp( row, 0, numRows - 1 );
	memory.current = row;
	event = { kitListEvent_t::CHOOSE, row, modifiers };

	const float top = height * static_cast<float>( row );
	memory.scroll.y = std::clamp(
		memory.scroll.y, std::max( 0.0f, top + height - memory.room ), top );
}

// In the middle, if it can't be seen already
void idListWidget::Reveal( int row ) {
	memory.current = std::clamp( row, 0, numRows - 1 );

	const float top = height * static_cast<float>( memory.current );
	if ( top < memory.scroll.y
		|| top + height > memory.scroll.y + memory.room ) {
		memory.scroll.y =
			std::max( 0.0f, top - ( memory.room - height ) * 0.5f );
	}
}

void idListWidget::TakeKeys() {
	const kitId_t id = list.Id();
	const int     page =
		std::max( 1, static_cast<int>( memory.room / height ) - 1 );

	const std::pair<kitKey_t, int> steps[] = {
		{ KIT_KEY_UP, memory.current - 1 },
		{ KIT_KEY_DOWN, memory.current + 1 },
		{ KIT_KEY_PAGE_UP, memory.current - page },
		{ KIT_KEY_PAGE_DOWN, memory.current + page },
		{ KIT_KEY_HOME, 0 },
		{ KIT_KEY_END, numRows - 1 },
	};
	for ( const auto &[key, row] : steps ) {
		for ( const int modifiers : { 0, +KIT_SHIFT } ) {
			if ( ui.TakeKey( id, key, static_cast<uint8_t>( modifiers ) ) ) {
				GoTo( row, static_cast<uint8_t>( modifiers ) );
			}
		}
	}
	if ( memory.current >= 0 && ui.TakeKey( id, KIT_KEY_ENTER ) ) {
		event = { kitListEvent_t::OPEN, memory.current };
	}
}

// rows that nobody sees
void idListWidget::AddSpace( int rows ) {
	const idKitItem space = ui.Column();
	space->layout.height =
		KitFixed( height * static_cast<float>( rows ) / ui.Scale() );
}

// Right goes into a row and left out of it, like in every tree
void idListWidget::TakeTreeKeys( const idKitItem &item, int row ) {
	const bool open = item->Has( KIT_EXPANDED );

	if ( item->Has( KIT_EXPANDABLE )
		&& ui.TakeKey( list.Id(), open ? KIT_KEY_LEFT : KIT_KEY_RIGHT ) ) {
		event = { kitListEvent_t::TOGGLE, row };
	}
}

void idListWidget::AddRow( int row ) {
	const kitTheme_t &theme = ui.Theme();

	idKitItem item = ui.Open( kitRole_t::ROW, "", std::to_string( row ) );
	item->look = kitLook_t::ROW;
	item->flags |= KIT_ELIDE;
	item->layout = { .axis = kitAxis_t::X,
		.height = KitFixed( theme.rowHeight ),
		.align = kitAlign_t::CENTER,
		.justify = kitAlign_t::END };
	describe( row, item );
	if ( item->label.empty() ) {
		item->label = item->text;
	}

	// a tree has a place for the arrow in every row, a list has none
	const float indent = static_cast<float>( item->depth ) * theme.indent;
	const bool  isTree = item->depth > 0 || item->Has( KIT_EXPANDABLE );
	const float text = isTree ? KIT_ICON_SIZE + KIT_ICON_GAP : 4.0f;
	const float start = 4.0f + indent;
	item->layout.padding = { .left = start + text, .right = 4.0f };
	if ( item->Has( KIT_EXPANDABLE ) ) {
		item->layout.padding.left = start;
		item->icon = item->Has( KIT_EXPANDED ) ? kitIcon_t::CHEVRON_DOWN
											   : kitIcon_t::CHEVRON_RIGHT;
	}

	const kitSignal_t signal = ui.Behave( item, 0 );
	item->Set( KIT_FOCUSED, row == memory.current && list->Has( KIT_FOCUSED ) );
	item->Set( KIT_FOCUS_SHOWN,
		row == memory.current && list->Has( KIT_FOCUS_SHOWN ) );

	if ( signal.pressed ) {
		const float arrow = ui.Pixels( start + KIT_ICON_SIZE );
		memory.current = row;

		event = { kitListEvent_t::CHOOSE, row, signal.modifiers };
		if ( item->Has( KIT_EXPANDABLE ) && signal.mouse.x < arrow ) {
			event.type = kitListEvent_t::TOGGLE;
		} else if ( signal.clicks == 2 ) {
			event.type = kitListEvent_t::OPEN;
		}
	}
	if ( signal.menu ) { // it will be about this row
		memory.current = row;
		event = { kitListEvent_t::CHOOSE, row };
		forMenu = true;
	}
	if ( row == memory.current ) {
		TakeTreeKeys( item, row );
	}
}

kitListEvent_t idListWidget::Describe() {
	memory.current = std::min( memory.current, numRows - 1 );
	if ( numRows > 0 ) {
		TakeKeys(); // enter as well, which would be a click on the list
	}
	ui.Behave( list );
	list->flags |= KIT_CLIP;
	list->scroll = memory.scroll;

	// half a row at the top and at the bottom is a row more
	const float rowsAbove = std::floor( memory.scroll.y / height );
	const int   first = std::clamp( static_cast<int>( rowsAbove ), 0, numRows );
	const int   shown = static_cast<int>( memory.room / height ) + 2;
	const int   last = std::min( first + shown, numRows );

	AddSpace( first );
	for ( int row = first; row < last; row++ ) {
		AddRow( row );
	}
	AddSpace( numRows - last );

	if ( forMenu ) {
		ui.Invalidate(); // the press is still for the menu
	} else if ( event.type != kitListEvent_t::NONE ) {
		ui.Used();
	}
	return event;
}

} // namespace

kitListEvent_t KitList( idKit &ui, std::string_view label, int numRows,
	const kitDescribeRow_t &describe, kitLayout_t layout, int reveal ) {
	const idKitItem frame = ui.Row( { .width = layout.width,
		.height = layout.height,
		.align = kitAlign_t::START } );

	idKitItem list = ui.Open( kitRole_t::LIST, label );
	list->value = ui.Keep( std::to_string( numRows ) );
	list->layout = { .width = KitGrow(), .height = KitGrow(), .scrollY = true };

	idListWidget widget( ui, list, numRows, describe );
	if ( reveal >= 0 && numRows > 0 ) {
		widget.Reveal( reveal );
	}
	const kitListEvent_t event = widget.Describe();

	const kitId_t id = list.Id();
	list.Close();
	KitScrollBar( ui, id );
	return event;
}

/*
==============================================================================

    idKitOutline

==============================================================================
*/

void idKitOutline::SetDepths( std::vector<int> newDepths ) {
	depths = std::move( newDepths );
	closed.resize( depths.size() );
	FindRows();
}

bool idKitOutline::HasChildren( int item ) const {
	const size_t next = static_cast<size_t>( item ) + 1;
	return next < depths.size() && depths[next] > depths[item];
}

int idKitOutline::RowOf( int item ) const {
	const auto row = std::ranges::lower_bound( rows, item );
	return row != rows.end() && *row == item
		? static_cast<int>( row - rows.begin() )
		: -1;
}

void idKitOutline::SetOpen( int item, bool open ) {
	if ( closed[item] == open ) {
		closed[item] = !open;
		FindRows();
	}
}

void idKitOutline::Reveal( int item ) {
	int depth = depths[item];
	for ( int above = item - 1; above >= 0 && depth > 0; above-- ) {
		if ( depths[above] < depth ) {
			depth = depths[above];
			closed[above] = false;
		}
	}
	FindRows();
}

void idKitOutline::FindRows() {
	constexpr int NOTHING_CLOSED = 1 << 30;

	rows.clear();
	int hiddenBelow = NOTHING_CLOSED; // depth of the closed item above

	for ( int item = 0; item < static_cast<int>( depths.size() ); item++ ) {
		if ( depths[item] > hiddenBelow ) {
			continue;
		}
		hiddenBelow = closed[item] ? depths[item] : NOTHING_CLOSED;
		rows.push_back( item );
	}
}
