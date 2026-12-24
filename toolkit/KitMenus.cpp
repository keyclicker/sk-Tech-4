// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitMenus.h"

#include "KitWidgetParts.h"

constexpr float ITEM_PADDING = 6.0f; // units
constexpr float ITEM_END = 14.0f;

// where the text of an item begins, behind its icon
constexpr float ITEM_TEXT = ITEM_PADDING + KIT_ICON_SIZE + KIT_ICON_GAP;

/*
==============================================================================

    Items

==============================================================================
*/

static idKitItem OpenMenuItem( idKit &ui, std::string_view label,
	kitIcon_t icon, const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::MENU_ITEM, label, kitLook_t::MENU_ITEM, options );
	item->text = item->label;
	item->icon = icon;
	item->layout.padding = {
		.left = icon != kitIcon_t::NONE ? ITEM_PADDING : ITEM_TEXT,
		.right = ITEM_END,
	};
	return item;
}

// The mouse takes the keyboard along, and closes what was open beside it
static void FollowMouse(
	idKit &ui, const idKitItem &item, const kitSignal_t &signal ) {
	if ( signal.hovered && !signal.focused && ui.HasMouseMoved() ) {
		ui.ClosePopupsOn( item->layer );
		ui.SetFocus( item.Id() );
	}
}

bool KitMenuItem( idKit &ui, std::string_view label,
	const kitMenuItem_t &menuItem, const kitOptions_t &options ) {
	idKitItem item = OpenMenuItem( ui, label,
		menuItem.checked ? kitIcon_t::CHECK : options.icon, options );
	item->Set( KIT_CHECKED, menuItem.checked );
	if ( !menuItem.shortcut.empty() ) {
		item->value = ui.Keep( menuItem.shortcut );
		item->flags |= KIT_SHOWS_VALUE;
	}

	const kitSignal_t signal = ui.Behave( item );
	FollowMouse( ui, item, signal );
	if ( signal.clicked ) {
		ui.ClosePopups();
	}
	return signal.clicked;
}

/*
==============================================================================

    Menus

==============================================================================
*/

static void LayOutMenu( idKitItem &popup ) {
	popup->flags |= KIT_ROVING;
	popup->layout = {
		.width = KitFit( 120.0f ), .padding = KitEdges( 4.0f ), .scrollY = true
	};
}

idKitItem KitMenuBar( idKit &ui ) {
	idKitItem bar = ui.Open( kitRole_t::MENU_BAR, "" );
	bar->flags |= KIT_ROVING;
	bar->layout = { .axis = kitAxis_t::X,
		.height = KitFixed( ui.Theme().headerHeight ),
		.padding = KitEdges( ui.Theme().gap, 0.0f ),
		.align = kitAlign_t::CENTER };
	return bar;
}

idKitMenu KitMenu(
	idKit &ui, std::string_view label, const kitOptions_t &options ) {
	idKitItem title = KitOpenWidget(
		ui, kitRole_t::MENU, label, kitLook_t::MENU_TITLE, options );
	title->text = title->label;

	const kitId_t     id = title.Id();
	const kitSignal_t signal = ui.Behave( title );
	if ( signal.pressed || ( signal.clicked && !signal.held )
		|| ui.TakeKey( id, KIT_KEY_DOWN ) ) {
		ui.OpenPopup( id );
	}

	// from an open menu to the one beside it
	const int bar = ui.LastTree().Find( id );
	if ( bar != KIT_NO_NODE && ui.HasMouseMoved() && ui.IsUnderMouse( id )
		&& !ui.IsPopupOpen( id ) ) {
		const idKitTree &last = ui.LastTree();
		for ( int i = last[last[bar].parent].firstChild; i != KIT_NO_NODE;
			i = last[i].next ) {
			if ( ui.IsPopupOpen( last[i].id ) ) {
				ui.OpenPopup( id );
				break;
			}
		}
	}

	std::optional<idKitItem> popup =
		ui.Popup( title, kitRole_t::MENU, {}, label );
	if ( popup ) {
		LayOutMenu( *popup );
	}
	title->Set( KIT_EXPANDABLE );
	title->Set( KIT_EXPANDED, popup.has_value() );
	return { ui, std::move( title ), std::move( popup ) };
}

/*
================
idKitMenu::~idKitMenu

The arrows that no item wanted go to the menu beside this one
================
*/
idKitMenu::~idKitMenu() {
	if ( !popup ) {
		return;
	}
	popup->Close();

	const idKitTree &last = ui.LastTree();
	const int        own = last.Find( title.Id() );
	if ( title->look != kitLook_t::MENU_TITLE || own == KIT_NO_NODE ) {
		return;
	}
	const bool back = ui.TakeKey( KIT_KEY_LEFT );
	const bool forth = !back && ui.TakeKey( KIT_KEY_RIGHT );
	if ( !back && !forth ) {
		return;
	}

	std::vector<kitId_t> titles;
	size_t               at = 0;
	for ( int i = last[last[own].parent].firstChild; i != KIT_NO_NODE;
		i = last[i].next ) {
		if ( last[i].look == kitLook_t::MENU_TITLE
			&& !last[i].Has( KIT_DISABLED ) ) {
			at = i == own ? titles.size() : at;
			titles.push_back( last[i].id );
		}
	}
	if ( titles.size() > 1 ) {
		at = ( at + ( back ? titles.size() - 1 : 1 ) ) % titles.size();
		ui.SetFocus( titles[at] );
		ui.ClosePopupsOn( title->layer );
		ui.SetFocus( titles[at] );
		ui.OpenPopup( titles[at] );
	}
}

idKitMenu KitSubmenu(
	idKit &ui, std::string_view label, const kitOptions_t &options ) {
	idKitItem title = OpenMenuItem( ui, label, options.icon, options );
	title->Set( KIT_EXPANDABLE );
	title->layout.padding.right = ITEM_END + KIT_ICON_SIZE;

	const kitId_t     id = title.Id();
	const kitSignal_t signal = ui.Behave( title );
	const bool        byMouse = signal.hovered && ui.HasMouseMoved();
	FollowMouse( ui, title, signal );

	if ( !ui.IsPopupOpen( id )
		&& ( byMouse || signal.clicked || ui.TakeKey( id, KIT_KEY_RIGHT ) ) ) {
		ui.OpenPopup( id, {}, !byMouse );
	}

	std::optional<idKitItem> popup = ui.Popup(
		title, kitRole_t::MENU, { .side = kitFloat_t::RIGHT }, label );
	if ( popup ) {
		LayOutMenu( *popup );

		// back to the menu that it came from
		const int focused = ui.LastTree().Find( ui.Focus() );
		const int own = ui.LastTree().Find( popup->Id() );
		if ( focused != KIT_NO_NODE && own != KIT_NO_NODE
			&& ui.LastTree().IsInside( focused, own )
			&& ui.TakeKey( KIT_KEY_LEFT ) ) {
			ui.ClosePopup( id );
		}
	}
	title->Set( KIT_EXPANDED, popup.has_value() );
	return { ui, std::move( title ), std::move( popup ) };
}

std::optional<idKitItem> KitContextMenu(
	idKit &ui, const idKitItem &item, std::string_view label ) {
	const kitId_t id = item.Id();
	if ( const std::optional<kitVec_t> point = ui.WantsMenu( item ) ) {
		ui.OpenPopup( id, *point );
	}

	std::optional<idKitItem> popup = ui.Popup( item, kitRole_t::MENU,
		{ .side = kitFloat_t::POINT, .point = ui.PopupPoint( id ) }, label );
	if ( popup ) {
		LayOutMenu( *popup );
	}
	return popup;
}

/*
==============================================================================

    Dropdown

==============================================================================
*/

bool KitDropdown( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names, const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::DROPDOWN, label, kitLook_t::DROPDOWN, options );
	item->Set( KIT_EXPANDABLE );
	item->layout.padding = { .left = KIT_WIDGET_PADDING,
		.right = KIT_ICON_SIZE + 6.0f };

	const kitId_t     id = item.Id();
	const kitSignal_t signal = ui.Behave( item );
	const int         num = static_cast<int>( names.size() );
	const int         before = chosen;

	if ( signal.pressed || ( signal.clicked && !signal.held ) ) {
		ui.OpenPopup( id );
	}
	if ( ui.TakeKey( id, KIT_KEY_LEFT ) ) {
		chosen = std::max( chosen - 1, 0 );
	}
	if ( ui.TakeKey( id, KIT_KEY_RIGHT ) ) {
		chosen = std::min( chosen + 1, num - 1 );
	}

	if ( auto popup = ui.Popup( item, kitRole_t::MENU,
			 { .side = kitFloat_t::BELOW, .asWideAsParent = true }, label ) ) {
		LayOutMenu( *popup );
		for ( int i = 0; i < num; i++ ) {
			if ( KitMenuItem( ui, names[i], { .checked = i == chosen } ) ) {
				chosen = i;
			}
		}
		item->Set( KIT_EXPANDED );
	}

	if ( chosen >= 0 && chosen < num ) {
		item->text = item->value = ui.Keep( names[chosen] );
	}
	return chosen != before;
}
