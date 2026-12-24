// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "KitWidgets.h"

/*
==============================================================================

    Areas

    The window is split into areas, and each shows what its user wants there.
    An area can be split again, and closed: what is beside it takes its room.
    The program owns this and can save it, the widget lets the user change it.

==============================================================================
*/

class idKitAreas {
public:
	using area_t = int; // a number that an area has as long as it exists

	// one area. What a content is, only the program knows
	explicit idKitAreas( int content = 0 );

	int Content( area_t area ) const { return parts[area].content; }
	void SetContent( area_t area, int content ) {
		parts[area].content = content;
	}
	std::vector<area_t> All() const; // from the left and the top
	int NumAreas() const;

	// The new one is at the right or below, and shows the same. Part is how
	// much the old one keeps
	area_t Split( area_t area, kitAxis_t axis, float part = 0.5f );

	bool CanClose( area_t area ) const { return parts[area].above >= 0; }
	void Close( area_t area );

	// Whether closing the one gives its room to where the other is
	bool CanJoin( area_t area, area_t closing ) const;

	// As text and back: "x0.25(0,y0.5(1,2))". The numbers are contents
	std::string ToText() const;
	static std::expected<idKitAreas, std::string> FromText(
		std::string_view text );

private:
	friend class idAreasWidget;

	// an area, or two parts with a line between them
	struct part_t {
		int       above = -1;             // the part it is in
		int       inside[2] = { -1, -1 }; // -1 in an area
		kitAxis_t axis = kitAxis_t::X;
		float     share = 0.5f; // of the first
		int       content = 0;
		bool      used = false;
	};
	std::vector<part_t> parts;
	int                 root = 0;

	int Add();
	bool IsArea( int part ) const { return parts[part].inside[0] < 0; }
	int Beside( int part ) const;
	void Append( std::string &text, int part ) const;
	int Parse( std::string_view &text );
};

// Describe all areas. The function says what is in one and gives the item a
// label. An area begins with an idKitAreaHeader usually
using kitDescribeArea_t =
	std::function<void( idKitAreas::area_t area, idKitItem &item )>;
void KitAreas(
	idKit &ui, idKitAreas &areas, const kitDescribeArea_t &describe );

// The row at the top of an area. The program puts its own into it until the
// end of the block. Its last button splits the area and closes it, by a menu
// or by dragging it: into the area to split it, onto another one to close that
class idKitAreaHeader {
public:
	idKitAreaHeader( idKit &ui, idKitAreas &areas, idKitAreas::area_t area );
	~idKitAreaHeader();

	idKitAreaHeader( const idKitAreaHeader & ) = delete;
	idKitAreaHeader &operator=( const idKitAreaHeader & ) = delete;

private:
	idKit             &ui;
	idKitAreas        &areas;
	idKitAreas::area_t area;
	kitId_t            areaId;
	idKitItem          row;
	idKitItem          content; // of the program

	void DescribeButton();
	void Drag( const kitSignal_t &signal );
	void Preview( const kitRect_t &rect );
};
