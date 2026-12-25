// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>

#include "KitWidgets.h"

/*
==============================================================================

    Lists, trees and grids

    Only the rows that can be seen are described, so a list costs the same
    with ten rows and with a hundred thousand. All rows have one height.

    A grid is a list of tiles, as many beside each other as there is room for.

    The program knows what is selected, and hears what the user has done:

        const kitListEvent_t event = KitList( ui, "Entities", numRows,
            [&]( int row, idKitItem &item ) {
                item->text = ui.Keep( names[row] );
                item->Set( KIT_SELECTED, row == selected );
            } );
        if ( event.type == kitListEvent_t::CHOOSE ) {
            selected = event.row;
        }

==============================================================================
*/

struct kitListEvent_t {
	enum type_t : uint8_t {
		NONE,
		CHOOSE, // a click, or the arrows went there
		OPEN,   // a double click or enter
		TOGGLE, // open or close what is below it in a tree

		// of a tile: the mouse has taken it along, and let it go. The first
		// one comes in every description until then
		DRAG,
		DROP
	};

	type_t  type = NONE;
	int     row = -1;
	uint8_t modifiers = 0; // ctrl adds to a selection, shift extends it
};

// Describes a row: its text and icon, KIT_SELECTED, its label if that isn't
// the text, and widgets at its end. For a tree also the depth, and
// KIT_EXPANDABLE and KIT_EXPANDED
using kitDescribeRow_t = std::function<void( int row, idKitItem &item )>;

// Reveal is a row to scroll to now, for a program that has chosen it by itself
kitListEvent_t KitList( idKit &ui, std::string_view label, int numRows,
	const kitDescribeRow_t &describe, kitLayout_t layout = {},
	int reveal = -1 );

// Rows of a grid are its tiles, which are columns. The size is in units, they
// are wider if there is room left
kitListEvent_t KitGrid( idKit &ui, std::string_view label, int numTiles,
	kitVec_t size, const kitDescribeRow_t &describe, kitLayout_t layout = {},
	int reveal = -1 );

// Which rows a tree has, by what is open. The items are given in the order of
// the open tree, every one before what is below it
class idKitOutline {
public:
	// Items keep their state if the new ones have the same numbers
	void SetDepths( std::vector<int> newDepths );

	int NumRows() const { return static_cast<int>( rows.size() ); }
	int ItemOf( int row ) const { return rows[row]; }
	int RowOf( int item ) const; // -1 if something above it is closed
	int Depth( int item ) const { return depths[item]; }
	bool HasChildren( int item ) const;
	bool IsOpen( int item ) const { return !closed[item]; }

	void SetOpen( int item, bool open );
	void Toggle( int item ) { SetOpen( item, closed[item] ); }
	void Reveal( int item ); // open all above it

private:
	std::vector<int>  depths;
	std::vector<bool> closed;
	std::vector<int>  rows; // items that are not hidden

	void FindRows();
};
