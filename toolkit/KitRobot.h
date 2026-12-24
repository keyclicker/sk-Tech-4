// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <string>
#include <string_view>

#include "Kit.h"

/*
==============================================================================

    A user made of code

    Finds widgets in the tree by their labels and sends the events that a
    person would cause, so a test or an agent goes the same way as everybody
    else. See idKitTree::Find for the paths.

    A script has a command on each line:

        click Transform > X         move, press and release the left button
        double click Name           menu Outliner        (the right button)
        hover Save                  drag Strength 40 0   (pixels)
        key ctrl+shift+Z            type Привіт
        scroll Outliner 10
        shift+click Row 3           ctrl+drag Strength 40 0

    What is in a picture has no label, only a place, as a part of its size. A
    drag can stop on its way, and with another button:

        click Camera @ 0.5 0.5      press right Camera @ 0.5 0.5
        move Camera @ 0.6 0.5       release
        hold W                      let W

==============================================================================
*/

class idKitRobot {
public:
	using result_t = std::expected<void, std::string>; // what went wrong

	idKitRobot( idKit &ui, idKit::program_t program )
		: ui( ui ), program( std::move( program ) ) {}

	result_t Hover( std::string_view path );
	result_t Click( std::string_view path, int clicks = 1 );
	result_t Menu( std::string_view path );
	result_t Drag( std::string_view path, kitVec_t by );
	result_t Scroll( std::string_view path, float lines );
	result_t Key( std::string_view name ); // "ctrl+shift+Z", "enter", "F6"
	result_t Type( std::string_view text );

	// The parts of a drag. Move goes there while the button is held
	result_t PressOn( std::string_view path, kitButton_t button );
	result_t MoveTo( std::string_view path );
	result_t Release();
	result_t Hold( std::string_view key, bool down );

	// One line of a script
	result_t Do( std::string_view line );

	// null if there is none
	const kitNode_t *Find( std::string_view path ) const;

private:
	idKit           &ui;
	idKit::program_t program;
	kitVec_t         mouse;
	uint8_t          modifiers = 0; // for what the mouse does
	kitButton_t      pressed = kitButton_t::LEFT;

	std::expected<kitVec_t, std::string> PointOf( std::string_view path );
	void Send( kitEvent_t event );
	void Press( kitVec_t point, kitButton_t button, int clicks );
};
