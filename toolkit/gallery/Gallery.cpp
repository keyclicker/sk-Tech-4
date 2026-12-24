// SPDX-License-Identifier: GPL-3.0-or-later

#include "Gallery.h"

#include <cstdio>

#include "../KitMenus.h"

static constexpr std::string_view CONTENTS[] = { "Controls", "Level",
	"Properties", "Plan", "Theme" };
static_assert( std::size( CONTENTS ) == idGallery::NUM_CONTENTS );

// the level at the left, its plan in the middle, details at the right
static constexpr std::string_view LAYOUT =
	"x0.21(1,x0.7(y0.47(3,0),y0.52(2,4)))";

idGallery::idGallery() {
	std::vector<int> depths;
	depths.reserve( level.entities.size() );
	for ( const galleryEntity_t &entity : level.entities ) {
		depths.push_back( entity.kind == galleryEntity_t::ROOM ? 0 : 1 );
	}
	outline.SetDepths( std::move( depths ) );

	// one room is open, with a light chosen in it
	for ( int i = idGalleryLevel::ROOMS - 1; i > 0; i-- ) {
		outline.SetOpen( i * ( idGalleryLevel::THINGS + 1 ), false );
	}
	int entity = 1;
	while ( level.entities[entity].kind != galleryEntity_t::LIGHT ) {
		entity++;
	}
	Select( entity );
	status.clear();

	ResetAreas();
}

void idGallery::ResetAreas() {
	areas = *idKitAreas::FromText( LAYOUT );
	maps.clear();
}

/*
==============================================================================

    The window

==============================================================================
*/

void idGallery::Describe( idKit &ui ) {
	for ( auto &[area, map] : maps ) {
		map.used = false;
	}

	if ( ui.Shortcut( 'C', KIT_CTRL ) ) {
		CopyName( ui );
	}
	if ( ui.Shortcut( 'F', KIT_CTRL ) ) {
		const int field = ui.LastTree().Find( "text-field:Search" );
		if ( field != KIT_NO_NODE ) {
			ui.SetFocus( ui.LastTree()[field].id );
		}
	}

	DescribeMenus( ui );
	{
		const idKitItem middle = ui.Column( { .height = KitGrow() } );
		KitAreas( ui, areas, [&]( idKitAreas::area_t area, idKitItem &item ) {
			DescribeArea( ui, area, item );
		} );
	}
	DescribeStatus( ui );
}

void idGallery::DescribeMenus( idKit &ui ) {
	const idKitItem bar = KitMenuBar( ui );

	if ( const idKitMenu menu = KitMenu( ui, "Gallery" ); menu ) {
		if ( KitMenuItem( ui, "Reset areas" ) ) {
			ResetAreas();
		}
#ifndef __EMSCRIPTEN__
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Quit" ) ) {
			quit = true;
		}
#endif
	}
	if ( const idKitMenu menu = KitMenu( ui, "View" ); menu ) {
		if ( const idKitMenu sizes = KitSubmenu( ui, "Scale" ); sizes ) {
			if ( KitMenuItem(
					 ui, "Of the screen", { .checked = scale == 0.0f } ) ) {
				scale = 0.0f;
			}
			KitSeparator( ui );
			for ( const float size : { 1.0f, 1.25f, 1.5f, 2.0f } ) {
				char text[16];
				snprintf( text, sizeof( text ), "%.0f %%", size * 100.0f );
				if ( KitMenuItem( ui, text, { .checked = scale == size } ) ) {
					scale = size;
				}
			}
		}
		if ( KitMenuItem( ui, "Show times", { .checked = showTimes } ) ) {
			showTimes = !showTimes;
		}
	}

	KitSpacer( ui );
	static constexpr std::string_view THEMES[] = { "Dark", "Light" };
	int                               chosen = isLight;
	if ( KitChoice( ui, "Theme", chosen, THEMES ) ) {
		isLight = chosen == 1;
	}
}

void idGallery::DescribeArea(
	idKit &ui, idKitAreas::area_t area, idKitItem &item ) {
	int content = areas.Content( area );
	item->label = CONTENTS[content];

	{
		const idKitAreaHeader header( ui, areas, area );
		if ( KitDropdown( ui, "Shows", content, CONTENTS ) ) {
			areas.SetContent( area, content );
		}
	}

	switch ( areas.Content( area ) ) {
		case WIDGETS: DescribeWidgets( ui ); break;
		case LEVEL: DescribeLevel( ui ); break;
		case PROPERTIES: DescribeProperties( ui ); break;
		case MAP: DescribeMap( ui, area ); break;
		case THEME: DescribeTheme( ui ); break;
		default: break;
	}
}

void idGallery::DescribeStatus( idKit &ui ) {
	const idKitItem bar = ui.Row( { .width = KitGrow(),
		.height = KitFixed( ui.Theme().rowHeight ),
		.padding = KitEdges( ui.Theme().padding, 0.0f ),
		.gap = 16.0f } );
	bar->look = kitLook_t::STRIP;

	KitLabel( ui,
		status.empty() ? "Drag the button at the end of a header "
						 "to split an area"
					   : std::string_view( status ),
		{ .key = "Status", .tone = kitTone_t::MUTED } );
	KitSpacer( ui );

	char text[64];
	if ( showTimes ) {
		snprintf( text, sizeof( text ), "%d nodes, %.2f + %.2f ms",
			ui.LastTree().Num(), times.describe, times.paint );
		KitLabel( ui, text,
			{ .key = "Times",
				.tip = "Describing with the layout, and painting" } );
	}
	snprintf( text, sizeof( text ), "%.0f × %.0f, %.0f %%",
		static_cast<double>( ui.ViewSize().x ),
		static_cast<double>( ui.ViewSize().y ),
		static_cast<double>( ui.Scale() * 100.0f ) );
	KitLabel( ui, text, { .key = "Size", .tone = kitTone_t::MUTED } );
}
