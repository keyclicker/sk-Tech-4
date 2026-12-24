// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../KitAreas.h"
#include "../KitDrawList.h"
#include "../KitLists.h"
#include "GalleryLevel.h"

/*
==============================================================================

    The gallery

    A small editor of a level that does not exist, with every widget in every
    state in it. It is what the toolkit is looked at, tested and measured
    with, and the example of how a program uses it.

==============================================================================
*/

class idGallery {
public:
	// what an area shows. The numbers are in the text of a layout
	enum content_t {
		WIDGETS,
		LEVEL,
		PROPERTIES,
		MAP,
		THEME,

		NUM_CONTENTS
	};

	enum page_t {
		PAGE_CONTROLS,
		PAGE_TEXT,
		PAGE_DENSE,
	};

	struct times_t {
		double describe = 0.0; // milliseconds, with the layout
		double paint = 0.0;
	};

	// The plan of the level in an area. Whoever has a GPU draws it
	struct map_t {
		kitImage_t image = KIT_NO_IMAGE;
		kitId_t    node = KIT_NO_ID;
		kitVec_t   center;
		float      zoom = 0.45f; // units of the screen for one of the level
		bool       used = false;
	};

	idGallery();

	void Describe( idKit &ui );

	// Asked by whoever owns the window
	const kitTheme_t &Theme() const { return themes[isLight]; }
	float Scale() const { return scale; } // 0 is the window's
	bool WantsToQuit() const { return quit; }
	void SetTimes( const times_t &newTimes ) { times = newTimes; }

	std::map<idKitAreas::area_t, map_t> &Maps() { return maps; }
	void PaintMap( idKitDrawList &list, const map_t &map, kitVec_t size,
		float pixelsOfUnit ) const;

	// for scripts and tests
	void SetTheme( bool light ) { isLight = light; }
	void SetScale( float newScale ) { scale = newScale; }
	void SetPage( page_t newPage ) { page = newPage; }
	void SetAreas( idKitAreas newAreas ) { areas = std::move( newAreas ); }

	// About 2000 widgets, for measurements
	void DescribeDense( idKit &ui );

private:
	kitTheme_t themes[2] = { KitTheme_Dark(), KitTheme_Light() };
	bool       isLight = false;
	float      scale = 0.0f;
	bool       quit = false;
	bool       showTimes = false;
	times_t    times;

	idKitAreas  areas;
	std::string status;

	std::map<idKitAreas::area_t, map_t> maps;

	// the level
	idGalleryLevel   level;
	idKitOutline     outline;
	int              selected = 0;
	std::string      search;
	std::string      searched; // what the matches are of
	std::vector<int> matches;

	// the widgets
	int         page = PAGE_CONTROLS;
	int         clicks = 0;
	bool        snap = true;
	bool        grid = false;
	bool        yes = true;
	int         axis = 0;
	int         tool = 1;
	int         quality = 2;
	double      strength = 0.65;
	double      angle = 45.0;
	double      count = 12.0;
	double      offset = -0.125;
	kitColor_t  color = kitColor_t::Hex( 0xd9643a );
	std::string name = "airlock_door";
	std::string note;

	struct cell_t {
		double number = 0.0;
		bool   on = false;
		int    chosen = 0;
	};
	std::vector<cell_t> cells;

	void ResetAreas();

	void DescribeMenus( idKit &ui );
	void DescribeArea( idKit &ui, idKitAreas::area_t area, idKitItem &item );
	void DescribeStatus( idKit &ui );

	// GalleryWidgets.cpp
	void DescribeWidgets( idKit &ui );
	void DescribeControls( idKit &ui );
	void DescribeText( idKit &ui );
	void DescribeTheme( idKit &ui );

	// GalleryLevel.cpp
	void DescribeLevel( idKit &ui );
	void DescribeEntityRow( idKit &ui, int entity, idKitItem &item );
	void DescribeEntityMenu( idKit &ui );
	void DescribeProperties( idKit &ui );
	void DescribeMap( idKit &ui, idKitAreas::area_t area );
	void FindMatches();
	void Select( int entity );
	void CopyName( idKit &ui );
	void ShowOnMaps( int entity );
};
