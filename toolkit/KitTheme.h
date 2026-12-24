// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <span>
#include <string_view>

#include "KitTypes.h"

/*
==============================================================================

    Theme

    What everything looks like, as plain data. A program takes one of the two
    that are here or fills in its own.

    The colors are named by what they are for. An "ink" is the text on the
    color that it is named after.

==============================================================================
*/

struct kitTheme_t {
	std::string_view name;

	// from the bottom up
	kitColor_t ground; // between the areas
	kitColor_t panel;
	kitColor_t header;
	kitColor_t popup;
	kitColor_t field; // something to fill in, deeper than the panel
	kitColor_t fieldHover;
	kitColor_t button; // something to press, higher than the panel
	kitColor_t buttonHover;
	kitColor_t buttonHeld;

	kitColor_t line; // around fields and popups
	kitColor_t rule; // between rows of the same panel
	kitColor_t shadow;

	kitColor_t text;
	kitColor_t muted;
	kitColor_t disabled;

	kitColor_t accent; // what is on, chosen or most important
	kitColor_t accentHover;
	kitColor_t accentInk;
	kitColor_t chosen; // a selected row, a filled part of a number
	kitColor_t chosenInk;
	kitColor_t focus; // the ring around what has the keyboard

	kitColor_t good;
	kitColor_t bad;

	// units
	float textSize = 13.0f;
	float monoSize = 12.0f;
	float rowHeight = 22.0f; // of a button, a field and a row of a list
	float headerHeight = 28.0f;
	float gap = 4.0f;
	float padding = 8.0f; // of a panel
	float indent = 14.0f; // of a level of a tree
	float radius = 3.0f;
	float cut = 6.0f; // the corner that is cut off a header or a tab
	float scrollBar = 10.0f;
};

const kitTheme_t &KitTheme_Dark();
const kitTheme_t &KitTheme_Light();

// The colors by name, for a table or a file of them
struct kitThemeColor_t {
	std::string_view name;
	kitColor_t kitTheme_t::*color;
};
std::span<const kitThemeColor_t> KitTheme_Colors();

// How well one color can be told from the other, 1 to 21, as WCAG counts it.
// Text needs 4.5, the edge of a widget 3
float KitTheme_Contrast( kitColor_t a, kitColor_t b );
