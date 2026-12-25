// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Kit.h"

/*
==============================================================================

    Widgets

    Each is a function that describes itself and says what the user did. The
    label is what a person reads, and what a test or an agent looks for.

==============================================================================
*/

// what most of them can be told, and need not
struct kitOptions_t {
	std::string_view key;   // if the label is not the only one like it
	std::string_view tip;   // what it does, shown when the mouse rests
	kitSize_t        width; // its content decides
	kitTone_t        tone = kitTone_t::NORMAL;
	kitIcon_t        icon = kitIcon_t::NONE;
	bool             disabled = false;
};

void KitLabel(
	idKit &ui, std::string_view text, const kitOptions_t &options = {} );
void KitHeading(
	idKit &ui, std::string_view text, const kitOptions_t &options = {} );

// Several lines, as wide as there is room
void KitParagraph(
	idKit &ui, std::string_view text, const kitOptions_t &options = {} );

// Takes the room that is left in a row or a column
void KitSpacer( idKit &ui );

// True when it is pressed
bool KitButton(
	idKit &ui, std::string_view label, const kitOptions_t &options = {} );

// One that shows only its icon. The label is its tip, without another one
bool KitIconButton( idKit &ui, std::string_view label, kitIcon_t icon,
	const kitOptions_t &options = {} );

// A button that stays down as long as the value is true. These return whether
// the user has changed the value
bool KitToggle( idKit &ui, std::string_view label, bool &value,
	const kitOptions_t &options = {} );
bool KitCheckbox( idKit &ui, std::string_view label, bool &value,
	const kitOptions_t &options = {} );

// One of a few, side by side
bool KitChoice( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names, const kitOptions_t &options = {} );

// One of many, in a list that opens
bool KitDropdown( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names, const kitOptions_t &options = {} );

// A line between two parts of a column or a row
void KitSeparator( idKit &ui );

// As large as the layout says, stretched
void KitImage(
	idKit &ui, std::string_view label, kitImage_t image, kitLayout_t layout );

/*
==============================================================================

    Values that change bit by bit

    A drag changes one many times, and is one step for an undo.

==============================================================================
*/

enum kitEdit_t : uint8_t {
	KIT_EDIT_NONE = 0,
	KIT_EDIT_CHANGING, // it is another one now, and may change again
	KIT_EDIT_DONE      // the user has let it go, with a value that is new
};

struct kitNumber_t {
	double min = -1e30;
	double max = 1e30; // with both, the field shows how far it is
	double step = 0.1; // of an arrow key and of a pixel of a drag
	int    decimals = 3;
	bool   isShort = false; // no zeros at the end, `-2272` and `0.5`

	std::string_view unit; // behind the number, "°" or " m"
};

// Drag it, type into it, step it with the arrows. Shift is finer, ctrl goes
// to round numbers
kitEdit_t KitNumber( idKit &ui, std::string_view label, double &value,
	const kitNumber_t &number = {}, const kitOptions_t &options = {} );

struct kitText_t {
	std::string_view hint;         // shown while it is empty
	bool             live = false; // the value follows every letter
	// Enter gives the keyboard back, for a program where letters are commands
	bool             leaves = false;
	bool             begins = false; // has the keyboard when it is new
};

// Enter and leaving the field take the text over, escape gives it up
kitEdit_t KitTextField( idKit &ui, std::string_view label, std::string &value,
	const kitText_t &text = {}, const kitOptions_t &options = {} );

// A color, and the numbers that it is made of when it is pressed
kitEdit_t KitSwatch( idKit &ui, std::string_view label, kitColor_t &color,
	const kitOptions_t &options = {} );

/*
==============================================================================

    What holds others

==============================================================================
*/

// A row that begins with the name of what is in it, in a column of names
[[nodiscard]] idKitItem KitProperty( idKit &ui, std::string_view label );

// Something with a head that can be closed. What is in it is described only
// if it is open:
//
//     if ( const idKitSection section( ui, "Shadows" ); section ) {
//         ...
//     }
class idKitSection {
public:
	idKitSection( idKit &ui, std::string_view label, bool open = true );

	explicit operator bool() const { return body.has_value(); }

private:
	idKitItem                frame;
	std::optional<idKitItem> body;
};

// Tabs, the program describes the page that is chosen below them
bool KitTabs( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names );

// A column that scrolls when it is too high for its place
class idKitScrollArea {
public:
	idKitScrollArea(
		idKit &ui, std::string_view label, kitLayout_t layout = {} );
	~idKitScrollArea();

	idKitScrollArea( const idKitScrollArea & ) = delete;
	idKitScrollArea &operator=( const idKitScrollArea & ) = delete;

private:
	idKit    &ui;
	idKitItem frame; // the content and the bar beside it
	idKitItem content;
};
