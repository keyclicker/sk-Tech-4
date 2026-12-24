// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "../KitTypes.h"

/*
==============================================================================

    A level to show, a hundred thousand things of our own

    It is always the same one, so that pictures of it can be compared.

==============================================================================
*/

struct galleryEntity_t {
	enum kind_t : uint8_t {
		ROOM, // the ones after it are in it
		LIGHT,
		DOOR,
		PIPE,
		CRATE,
		SENSOR
	};

	std::string name;
	kind_t      kind = ROOM;
	bool        visible = true;
	bool        locked = false;

	double     origin[3] = {};
	double     angle = 0.0;
	double     size = 32.0; // the radius of a light
	double     strength = 1.0;
	kitColor_t color = kitColor_t::Hex( 0xffe2b0 );
};

class idGalleryLevel {
public:
	static constexpr int ROOMS = 100;
	static constexpr int THINGS = 999; // in each

	static constexpr double ROOM_WIDTH = 1024.0;
	static constexpr double ROOM_DEPTH = 640.0;

	std::vector<galleryEntity_t> entities;

	idGalleryLevel();

	static int RoomOf( int entity ) {
		return entity / ( THINGS + 1 ) * ( THINGS + 1 );
	}
};
