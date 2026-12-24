// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../KitMenus.h"
#include "Gallery.h"

/*
==============================================================================

    idGalleryLevel

==============================================================================
*/

static const char *KindName( galleryEntity_t::kind_t kind ) {
	static constexpr const char *NAMES[] = { "room", "light", "door", "pipe",
		"crate", "sensor" };
	return NAMES[kind];
}

idGalleryLevel::idGalleryLevel() {
	entities.reserve( static_cast<size_t>( ROOMS ) * ( THINGS + 1 ) );

	// the same numbers everywhere, which rand() doesn't promise
	uint32_t   seed = 4;
	const auto random = [&]( int below ) {
		seed = seed * 1664525u + 1013904223u;
		return static_cast<int>( ( seed >> 8 ) % below );
	};
	const auto add = [&]( galleryEntity_t::kind_t kind, int number ) {
		char name[32];
		snprintf( name, sizeof( name ),
			kind == galleryEntity_t::ROOM ? "%s_%02d" : "%s_%03d",
			KindName( kind ), number );
		entities.push_back( { .name = name, .kind = kind } );
		return &entities.back();
	};

	for ( int i = 0; i < ROOMS; i++ ) {
		const double left = ( i % 10 ) * ( ROOM_WIDTH + 64.0 );
		const double top = ( i / 10 ) * ( ROOM_DEPTH + 64.0 );

		galleryEntity_t *room = add( galleryEntity_t::ROOM, i + 1 );
		room->origin[0] = left + ROOM_WIDTH * 0.5;
		room->origin[1] = top + ROOM_DEPTH * 0.5;

		for ( int j = 0; j < THINGS; j++ ) {
			const auto kind =
				static_cast<galleryEntity_t::kind_t>( 1 + random( 5 ) );
			galleryEntity_t *thing = add( kind, j + 1 );

			thing->origin[0] = left + 32 + random( 60 ) * 16;
			thing->origin[1] = top + 32 + random( 36 ) * 16;
			thing->origin[2] = random( 16 ) * 16;
			thing->angle = random( 24 ) * 15;
			if ( kind == galleryEntity_t::LIGHT ) {
				thing->size = 96 + random( 10 ) * 16;
				thing->strength = 0.5 + random( 11 ) * 0.1;
				thing->color = random( 4 ) ? kitColor_t::Hex( 0xffd79a )
										   : kitColor_t::Hex( 0x8fc7ff );
			}
		}
	}
}

/*
==============================================================================

    The list of all that is in it

==============================================================================
*/

void idGallery::Select( int entity ) {
	selected = entity;
	outline.Reveal( entity );
	status = "Selected " + level.entities[entity].name;
}

void idGallery::CopyName( idKit &ui ) {
	ui.Platform().SetClipboard( level.entities[selected].name );
	status = "Copied " + level.entities[selected].name;
}

void idGallery::FindMatches() {
	if ( search == searched ) {
		return;
	}
	searched = search;
	matches.clear();

	for ( size_t i = 0; i < level.entities.size(); i++ ) {
		if ( level.entities[i].name.find( search ) != std::string::npos ) {
			matches.push_back( static_cast<int>( i ) );
		}
	}
}

void idGallery::DescribeEntityRow( idKit &ui, int entity, idKitItem &item ) {
	galleryEntity_t &thing = level.entities[entity];

	item->text = ui.Keep( thing.name );
	item->Set( KIT_SELECTED, entity == selected );
	if ( thing.locked ) {
		item->tone = kitTone_t::MUTED;
		KitLabel( ui, "locked", { .tone = kitTone_t::MUTED } );
	}
}

void idGallery::DescribeEntityMenu( idKit &ui ) {
	galleryEntity_t &thing = level.entities[selected];

	if ( KitMenuItem( ui, "Copy name", { .shortcut = "Ctrl+C" } ) ) {
		CopyName( ui );
	}
	if ( KitMenuItem( ui, "Show on map" ) ) {
		ShowOnMaps( selected );
	}
	KitSeparator( ui );
	if ( KitMenuItem( ui, "Visible", { .checked = thing.visible } ) ) {
		thing.visible = !thing.visible;
	}
	if ( KitMenuItem( ui, "Locked", { .checked = thing.locked } ) ) {
		thing.locked = !thing.locked;
	}
}

void idGallery::DescribeLevel( idKit &ui ) {
	const kitTheme_t &theme = ui.Theme();

	{
		const idKitItem row = ui.Row( { .width = KitGrow(),
			.padding = { 6.0f, 6.0f, 6.0f, 4.0f },
			.gap = theme.gap } );
		KitTextField( ui, "Search", search,
			{ .hint = "Search by name", .live = true },
			{ .width = KitGrow(), .icon = kitIcon_t::SEARCH } );
	}
	FindMatches();

	const bool isTree = search.empty();
	const int  numRows =
        isTree ? outline.NumRows() : static_cast<int>( matches.size() );
	const auto entityOf = [&]( int row ) {
		return isTree ? outline.ItemOf( row ) : matches[row];
	};

	if ( numRows == 0 ) {
		const idKitItem empty =
			ui.Column( { .padding = KitEdges( theme.padding ) } );
		KitParagraph(
			ui, "Nothing has this in its name.", { .tone = kitTone_t::MUTED } );
		return;
	}

	const idKitItem      around = ui.Column( { .height = KitGrow() } );
	const kitListEvent_t event =
		KitList( ui, "Entities", numRows, [&]( int row, idKitItem &item ) {
			const int entity = entityOf( row );
			if ( isTree ) {
				item->depth = outline.Depth( entity );
				item->Set( KIT_EXPANDABLE, outline.HasChildren( entity ) );
				item->Set( KIT_EXPANDED, outline.IsOpen( entity ) );
			}
			DescribeEntityRow( ui, entity, item );
		} );

	switch ( event.type ) {
		case kitListEvent_t::CHOOSE: Select( entityOf( event.row ) ); break;
		case kitListEvent_t::TOGGLE:
			outline.Toggle( entityOf( event.row ) );
			break;
		case kitListEvent_t::OPEN: {
			const int entity = entityOf( event.row );
			if ( isTree && outline.HasChildren( entity ) ) {
				outline.Toggle( entity );
			} else {
				ShowOnMaps( entity );
			}
			break;
		}
		case kitListEvent_t::NONE: break;
	}

	if ( const auto menu = KitContextMenu( ui, around, "Entity" ) ) {
		DescribeEntityMenu( ui );
	}
}

/*
==============================================================================

    What is known of one

==============================================================================
*/

void idGallery::DescribeProperties( idKit &ui ) {
	galleryEntity_t &thing = level.entities[selected];
	const bool       isRoom = thing.kind == galleryEntity_t::ROOM;

	const idKitScrollArea area( ui, "Values",
		{ .width = KitGrow(),
			.height = KitGrow(),
			.padding = KitEdges( 6.0f ),
			.gap = ui.Theme().gap } );

	const kitLayout_t general = { .width = KitGrow(),
		.padding = KitEdges( ui.Theme().padding, 0.0f ),
		.gap = ui.Theme().gap };
	{
		const idKitItem column = ui.Column( general );
		{
			const idKitItem row = KitProperty( ui, "Name" );
			if ( KitTextField( ui, "Name", thing.name, {},
					 { .width = KitGrow(), .disabled = thing.locked } )
				== KIT_EDIT_DONE ) {
				status = "Renamed to " + thing.name;
				searched.clear();
				matches.clear();
			}
		}
		const idKitItem row = KitProperty( ui, "State" );
		KitCheckbox( ui, "Locked", thing.locked,
			{ .tip = "Keep it from being changed by accident",
				.width = KitGrow() } );
	}
	const auto disabled = ui.Disabled( thing.locked );

	if ( const idKitSection section( ui, "Place" ); section ) {
		static constexpr std::string_view AXES[] = { "X", "Y", "Z" };
		for ( int i = 0; i < 3; i++ ) {
			const idKitItem row = KitProperty( ui, AXES[i] );
			if ( KitNumber( ui, AXES[i], thing.origin[i],
					 { .step = 1.0, .decimals = 2 }, { .width = KitGrow() } )
				== KIT_EDIT_DONE ) {
				status = "Moved " + thing.name;
			}
		}
		const idKitItem row = KitProperty( ui, "Angle" );
		KitNumber( ui, "Angle", thing.angle,
			{ .min = 0.0,
				.max = 360.0,
				.step = 1.0,
				.decimals = 1,
				.unit = "°" },
			{ .width = KitGrow() } );
	}

	if ( thing.kind == galleryEntity_t::LIGHT ) {
		if ( const idKitSection section( ui, "Light" ); section ) {
			{
				const idKitItem row = KitProperty( ui, "Color" );
				KitSwatch( ui, "Color", thing.color, { .width = KitGrow() } );
			}
			{
				const idKitItem row = KitProperty( ui, "Strength" );
				KitNumber( ui, "Strength", thing.strength,
					{ .min = 0.0, .max = 2.0, .step = 0.01, .decimals = 2 },
					{ .width = KitGrow() } );
			}
			const idKitItem row = KitProperty( ui, "Radius" );
			KitNumber( ui, "Radius", thing.size,
				{ .min = 16.0, .max = 512.0, .step = 1.0, .decimals = 0 },
				{ .width = KitGrow() } );
		}
	}

	if ( const idKitSection section( ui, "In the editor", !isRoom ); section ) {
		const idKitItem row = KitProperty( ui, "Show" );
		KitCheckbox( ui, "Visible", thing.visible, { .width = KitGrow() } );
	}
}

/*
==============================================================================

    The plan

    An image for the toolkit. What the engine draws will come into the
    interface in the same way.

==============================================================================
*/

// a few of all things, or nobody could tell them apart
static bool IsOnPlan( const galleryEntity_t &thing, int entity ) {
	return thing.visible && entity % 8 == 0;
}

void idGallery::ShowOnMaps( int entity ) {
	const galleryEntity_t &thing = level.entities[entity];
	for ( auto &[area, map] : maps ) {
		map.center = { static_cast<float>( thing.origin[0] ),
			static_cast<float>( thing.origin[1] ) };
	}
	status = "Showing " + thing.name;
}

void idGallery::DescribeMap( idKit &ui, idKitAreas::area_t area ) {
	const auto [found, isNew] = maps.try_emplace( area );
	map_t &map = found->second;
	if ( isNew ) {
		const galleryEntity_t &room =
			level.entities[idGalleryLevel::RoomOf( selected )];
		map.image = area + 1;
		map.center = { static_cast<float>( room.origin[0] ),
			static_cast<float>( room.origin[1] ) };
	}

	idKitItem item = ui.Open( kitRole_t::IMAGE, "Plan" );
	item->look = kitLook_t::IMAGE;
	item->image = map.image;
	item->layout.width = item->layout.height = KitGrow();
	item->cursor = kitCursor_t::CROSS;
	map.node = item.Id();
	map.used = true;

	// drag to move, the wheel goes nearer to what is under the mouse
	const kitSignal_t signal = ui.Behave( item, KIT_FOCUSABLE | KIT_TRACKS );
	const kitNode_t  *last = ui.Last( item.Id() );
	const kitVec_t    size =
        last ? kitVec_t{ last->rect.w, last->rect.h } : kitVec_t{};
	const auto toLevel = [&]( kitVec_t point ) {
		const float pixels = map.zoom * ui.Scale();
		return kitVec_t{ map.center.x + ( point.x - size.x * 0.5f ) / pixels,
			map.center.y + ( point.y - size.y * 0.5f ) / pixels };
	};

	if ( signal.wheel.y != 0.0f ) {
		const kitVec_t before = toLevel( signal.mouse );
		map.zoom = std::clamp(
			map.zoom * std::pow( 1.25f, -signal.wheel.y ), 0.05f, 8.0f );
		const kitVec_t after = toLevel( signal.mouse );
		map.center = map.center + before - after;
		ui.Used();
	}

	kitMemory_t &memory = ui.Memory( item.Id() );
	if ( signal.pressed ) {
		memory.scroll = map.center;
	}
	if ( signal.dragged ) {
		const float pixels = map.zoom * ui.Scale();
		map.center = { memory.scroll.x - signal.drag.x / pixels,
			memory.scroll.y - signal.drag.y / pixels };
	}

	// what is nearest to a click
	if ( signal.clicked && !signal.dragged ) {
		const kitVec_t point = toLevel( signal.mouse );
		const float    reach = 10.0f / map.zoom;
		float          nearest = reach;
		int            hit = -1;
		const int      room = idGalleryLevel::RoomOf( selected );

		for ( int i = room + 1; i <= room + idGalleryLevel::THINGS; i++ ) {
			const galleryEntity_t &thing = level.entities[i];
			const float            distance =
				( kitVec_t{ static_cast<float>( thing.origin[0] ),
					  static_cast<float>( thing.origin[1] ) }
					- point )
					.Length();
			if ( IsOnPlan( thing, i ) && distance < nearest ) {
				nearest = distance;
				hit = i;
			}
		}
		if ( hit >= 0 ) {
			Select( hit );
		}
	}
}

void idGallery::PaintMap( idKitDrawList &list, const map_t &map, kitVec_t size,
	float pixelsOfUnit ) const {
	const kitTheme_t &theme = Theme();
	const float       pixels = map.zoom * pixelsOfUnit;
	const auto        place = [&]( double x, double y ) {
        return kitVec_t{ std::round( size.x * 0.5f
									+ ( static_cast<float>( x ) - map.center.x )
										* pixels ),
            std::round( size.y * 0.5f
					   + ( static_cast<float>( y ) - map.center.y ) * pixels ) };
	};
	const kitRect_t all = { 0.0f, 0.0f, size.x, size.y };

	list.Clear();
	list.SetClip( all );
	list.Box( all, { .fill = theme.ground } );

	// lines of a grid that is never too dense
	float step = 16.0f;
	while ( step * pixels < 10.0f * pixelsOfUnit ) {
		step *= 4.0f;
	}
	const float line = std::max( 1.0f, std::floor( pixelsOfUnit ) );
	const auto  drawLines = [&]( float distance, kitColor_t color ) {
        const kitVec_t half = { size.x * 0.5f / pixels,
            size.y * 0.5f / pixels };
        for ( float x = std::ceil( ( map.center.x - half.x ) / distance );
            x * distance < map.center.x + half.x; x++ ) {
            list.Box( { place( x * distance, 0.0 ).x, 0.0f, line, size.y },
				 { .fill = color } );
        }
        for ( float y = std::ceil( ( map.center.y - half.y ) / distance );
            y * distance < map.center.y + half.y; y++ ) {
            list.Box( { 0.0f, place( 0.0, y * distance ).y, size.x, line },
				 { .fill = color } );
        }
	};
	drawLines( step, theme.line.WithAlpha( 50 ) );
	drawLines( step * 4.0f, theme.line.WithAlpha( 110 ) );

	// the rooms, and what is in the one that matters now
	const int room = idGalleryLevel::RoomOf( selected );
	for ( size_t i = 0; i < level.entities.size();
		i += idGalleryLevel::THINGS + 1 ) {
		const galleryEntity_t &walls = level.entities[i];
		const kitVec_t         from =
			place( walls.origin[0] - idGalleryLevel::ROOM_WIDTH * 0.5,
				walls.origin[1] - idGalleryLevel::ROOM_DEPTH * 0.5 );
		const kitVec_t to =
			place( walls.origin[0] + idGalleryLevel::ROOM_WIDTH * 0.5,
				walls.origin[1] + idGalleryLevel::ROOM_DEPTH * 0.5 );
		const bool isIt = static_cast<int>( i ) == room;

		list.Box( { from.x, from.y, to.x - from.x, to.y - from.y },
			{ .fill = theme.panel.WithAlpha( isIt ? 150 : 60 ),
				.line = isIt ? theme.muted : theme.line,
				.lineWidth = 2.0f * line,
				.corner = 48.0f * pixels,
				.cuts = KIT_TOP_RIGHT | KIT_BOTTOM_LEFT } );
	}

	const auto drawThing = [&]( const galleryEntity_t &thing, bool chosen ) {
		const kitVec_t at = place( thing.origin[0], thing.origin[1] );
		const bool     isLight = thing.kind == galleryEntity_t::LIGHT;
		const float    half = std::max( 2.0f,
			   std::round( ( isLight ? 5.0f : 4.0f )
				   * std::min( 1.0f, map.zoom * 1.5f ) * pixelsOfUnit ) );

		if ( isLight && chosen ) {
			const float radius = static_cast<float>( thing.size ) * pixels;
			list.Box(
				{ at.x - radius, at.y - radius, radius * 2.0f, radius * 2.0f },
				{ .fill = thing.color.WithAlpha( static_cast<uint8_t>(
					  std::min( 40.0 * thing.strength, 90.0 ) ) ),
					.line = thing.color,
					.lineWidth = line,
					.corner = radius } );
		}

		const kitRect_t dot = { at.x - half, at.y - half, half * 2.0f,
			half * 2.0f };
		if ( chosen ) {
			list.Box( dot.Inset( -3.0f * line ),
				{ .line = theme.accent, .lineWidth = 2.0f * line } );
		}
		list.Box( dot,
			{ .fill = isLight ? thing.color : theme.muted,
				.line = theme.ground,
				.lineWidth = line,
				.corner = isLight ? half : 0.0f } );
	};
	for ( int i = room + 1; i <= room + idGalleryLevel::THINGS; i++ ) {
		if ( IsOnPlan( level.entities[i], i ) && i != selected ) {
			drawThing( level.entities[i], false );
		}
	}
	if ( selected != room && level.entities[selected].visible ) {
		drawThing( level.entities[selected], true );
	}
}
