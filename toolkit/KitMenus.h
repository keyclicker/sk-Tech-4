// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "KitWidgets.h"

/*
==============================================================================

    Menus

        const idKitItem bar = KitMenuBar( ui );
        if ( const idKitMenu file = KitMenu( ui, "File" ); file ) {
            if ( KitMenuItem( ui, "Save", { .shortcut = "Ctrl+S" } ) ) {
                ...
            }
        }

    An item that is pressed closes them all. The shortcut is only shown, see
    idKit::Shortcut for making it work.

==============================================================================
*/

// A row of menus, the arrows go from one to the next
[[nodiscard]] idKitItem KitMenuBar( idKit &ui );

// Its title, and what is in it if it is open
class idKitMenu {
public:
	idKitMenu( idKit &ui, idKitItem title, std::optional<idKitItem> popup )
		: ui( ui ), title( std::move( title ) ), popup( std::move( popup ) ) {}
	~idKitMenu();

	idKitMenu( const idKitMenu & ) = delete;
	idKitMenu &operator=( const idKitMenu & ) = delete;

	explicit operator bool() const { return popup.has_value(); }

private:
	idKit                   &ui;
	idKitItem                title;
	std::optional<idKitItem> popup;
};

// In a menu bar, or anywhere else
[[nodiscard]] idKitMenu KitMenu(
	idKit &ui, std::string_view label, const kitOptions_t &options = {} );

// In another menu
[[nodiscard]] idKitMenu KitSubmenu(
	idKit &ui, std::string_view label, const kitOptions_t &options = {} );

// What opens on an item, or on anything in it, with the right button. Call it
// before the item is closed
[[nodiscard]] std::optional<idKitItem> KitContextMenu(
	idKit &ui, const idKitItem &item, std::string_view label );

struct kitMenuItem_t {
	std::string_view shortcut;
	bool             checked = false;
};
bool KitMenuItem( idKit &ui, std::string_view label,
	const kitMenuItem_t &menuItem = {}, const kitOptions_t &options = {} );
