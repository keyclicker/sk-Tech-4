// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "KitWidgets.h"

/*
==============================================================================

    What the widgets share. A program that writes its own can use it as well

==============================================================================
*/

constexpr float KIT_WIDGET_PADDING = 8.0f; // units

// A node of the height of a row, with what the options say
[[nodiscard]] idKitItem KitOpenWidget( idKit &ui, kitRole_t role,
	std::string_view label, kitLook_t look, const kitOptions_t &options );

enum class kitTyping_t : uint8_t {
	GOES_ON,
	CHANGED,
	TAKE,   // it has ended, the text is what the user wants
	GIVE_UP // it has ended, and nothing has happened
};

// Let the user type into an item, between StartEditing and StopEditing
kitTyping_t KitType(
	idKit &ui, const idKitItem &item, const kitSignal_t &signal );

// The bar of a node that scrolls, described after it in the same row
void KitScrollBar( idKit &ui, kitId_t scrolled );
