// SPDX-License-Identifier: GPL-3.0-or-later

#include "Kit.h"

/*
==============================================================================

    Input

    What events do to the interface itself: what is under the mouse, what has
    the keyboard, how far something is scrolled. It is found out from the
    tree, before the program is asked for the next one.

==============================================================================
*/

constexpr float DRAG_START = 3.0f; // units
constexpr float WHEEL_LINES = 3.0f;

/*
================
idKit::Route

Returns whether a widget may want the event, or shows something else now
================
*/
bool idKit::Route( const kitEvent_t &next ) {
	switch ( next.type ) {
		case kitEventType_t::MOUSE_MOVE: return RouteMove( next.position );
		case kitEventType_t::MOUSE_LEAVE: return RouteMove( { -1.0f, -1.0f } );

		case kitEventType_t::MOUSE_DOWN: return RoutePress( next );
		case kitEventType_t::MOUSE_UP:
			RouteMove( next.position );
			return held != KIT_NO_ID && next.button == heldButton;

		case kitEventType_t::WHEEL: return RouteWheel( next );

		case kitEventType_t::KEY_DOWN:
			if ( !IsKeyDown( next.key ) ) {
				keysDown.push_back( next.key );
			}
			tipAllowed = tipShown = false;
			return true;
		case kitEventType_t::KEY_UP:
			std::erase( keysDown, next.key );
			return false;

		case kitEventType_t::TEXT:
		case kitEventType_t::COMPOSE:
		case kitEventType_t::PASTE: return focus != KIT_NO_ID;

		case kitEventType_t::LEAVE:
			keysDown.clear(); // nobody tells us when they go up
			held = KIT_NO_ID;
			dragging = false;
			stale = true;
			return false;

		default: return false;
	}
}

/*
==============================================================================

    Mouse

==============================================================================
*/

void idKit::FindHovered() {
	int best = KIT_NO_NODE;

	for ( int i = tree.Num() - 1; i >= 0; i-- ) {
		const kitNode_t &node = tree[i];
		if ( !node.Has( KIT_HIT ) || !node.rect.Contains( mouse ) ) {
			continue;
		}
		if ( best != KIT_NO_NODE && node.layer <= tree[best].layer ) {
			continue;
		}

		// what is scrolled or cut away can't be hit
		const bool cut = node.parent != KIT_NO_NODE && !node.Has( KIT_FLOAT )
			&& !tree[node.parent].clip.Contains( mouse );
		if ( !cut ) {
			best = i;
		}
	}

	const kitId_t found = best != KIT_NO_NODE ? tree[best].id : KIT_NO_ID;
	if ( found != under ) {
		under = found;
		hoveredSince = platform.Time();
		tipAllowed = true;
		tipShown = false;
	}

	// a popup keeps the window below it from being used
	const bool blocked =
		best != KIT_NO_NODE && !popups.empty() && tree[best].layer == 0;
	hovered = blocked ? KIT_NO_ID : under;

	// while something is held nothing else is of interest
	if ( held != KIT_NO_ID && hovered != held ) {
		hovered = KIT_NO_ID;
	}
}

bool idKit::RouteMove( kitVec_t position ) {
	mouse = position;

	const kitId_t underBefore = under;
	const kitId_t hoveredBefore = hovered;
	FindHovered();

	if ( held != KIT_NO_ID ) {
		dragging |= ( mouse - pressPoint ).Length() > DRAG_START * view.scale;
		return true;
	}

	const int  node = tree.Find( hovered );
	const bool tracks = node != KIT_NO_NODE && tree[node].Has( KIT_TRACKS );
	return tracks || under != underBefore || hovered != hoveredBefore;
}

bool idKit::RoutePress( const kitEvent_t &next ) {
	RouteMove( next.position );
	if ( held != KIT_NO_ID ) {
		return false; // a second button
	}
	tipAllowed = tipShown = false;

	int       node = tree.Find( under );
	const int layer = node != KIT_NO_NODE ? tree[node].layer : 0;

	// beside a popup closes it and does nothing else
	if ( layer < static_cast<int>( popups.size() ) ) {
		ClosePopupsOn( layer );
		if ( layer == 0 ) {
			return false;
		}
		FindHovered();
	}

	held = hovered;
	heldButton = next.button;
	pressPoint = mouse;
	clicks = next.clicks;
	dragging = false;

	// the keyboard goes with the mouse, to the widget or what it is in
	focusShown = false;
	node = tree.Find( hovered );
	while ( node != KIT_NO_NODE && !tree[node].Has( KIT_FOCUSABLE ) ) {
		node = tree[node].parent;
	}
	focus = node != KIT_NO_NODE ? tree[node].id : KIT_NO_ID;
	return true;
}

bool idKit::RouteWheel( const kitEvent_t &next ) {
	RouteMove( next.position );
	if ( hovered == KIT_NO_ID ) {
		return false;
	}

	// shift turns the only wheel that most mice have
	kitVec_t wheel = next.wheel;
	if ( ( next.modifiers & KIT_SHIFT ) && wheel.x == 0.0f ) {
		std::swap( wheel.x, wheel.y );
	}
	const float line = Pixels( theme->rowHeight ) * WHEEL_LINES;

	const auto scroll = []( float &value, float by, float content,
							float room ) {
		const float wanted =
			std::clamp( value + by, 0.0f, std::max( 0.0f, content - room ) );
		return std::exchange( value, wanted ) != wanted;
	};

	for ( int i = tree.Find( hovered ); i != KIT_NO_NODE; i = tree[i].parent ) {
		const kitNode_t &node = tree[i];
		if ( node.Has( KIT_TRACKS ) ) {
			return true;
		}

		// the first that can go on, so an inner one passes it on at its end
		bool moved = false;
		if ( node.layout.scrollX ) {
			moved |= scroll( memory[node.id].scroll.x, wheel.x * line,
				node.content.x, node.rect.w );
		}
		if ( node.layout.scrollY ) {
			moved |= scroll( memory[node.id].scroll.y, wheel.y * line,
				node.content.y, node.rect.h );
		}
		if ( moved ) {
			tipShown = false;
			stale = true;
			return false;
		}
	}
	return false;
}

/*
==============================================================================

    Keyboard

    Tab goes through everything in the order of reading, but through a group
    with KIT_ROVING in one step. Arrows move in such a group, and elsewhere to
    what is seen in that direction.

==============================================================================
*/

bool idKit::IsKeyDown( uint16_t key ) const {
	return std::ranges::contains( keysDown, key );
}

void idKit::SetFocus( kitId_t id ) {
	if ( focus != id ) {
		focus = id;
		stale = true;
	}
	reveal = id;
}

void idKit::FocusByKey( int node ) {
	focusShown = true;
	focusMoved = true;
	stale = true;
	SetFocus( tree[node].id );
}

int idKit::GroupOf( int node ) const {
	int group = tree[node].parent;
	while ( group != KIT_NO_NODE && !tree[group].Has( KIT_ROVING ) ) {
		group = tree[group].parent;
	}
	return group;
}

/*
================
idKit::CollectStops

Where tab stops, in the topmost popup or in the window
================
*/
void idKit::CollectStops( std::vector<int> &stops ) const {
	const int layer = static_cast<int>( popups.size() );
	const int popup = popups.empty() ? 0 : tree.Find( popups.back().node );
	int       group = KIT_NO_NODE; // of the last stop

	for ( int i = 0; i < tree.Num(); i++ ) {
		const kitNode_t &node = tree[i];
		if ( node.layer != layer || !node.Has( KIT_FOCUSABLE )
			|| ( layer > 0 && !tree.IsInside( i, popup ) ) ) {
			continue;
		}

		const int own = GroupOf( i );
		if ( own == KIT_NO_NODE || own != group ) {
			stops.push_back( i );
			group = own;
			continue;
		}

		// one of a group: the one it was left at, or that is chosen
		const kitNode_t &present = tree[stops.back()];
		const bool       chosen = node.Has( KIT_SELECTED | KIT_CHECKED )
			&& !present.Has( KIT_SELECTED | KIT_CHECKED );
		if ( node.id == focus || ( chosen && present.id != focus ) ) {
			stops.back() = i;
		}
	}
}

void idKit::MoveFocus( bool forward ) {
	std::vector<int> stops;
	CollectStops( stops );
	if ( stops.empty() ) {
		return;
	}

	const auto current = std::ranges::find_if(
		stops, [&]( int stop ) { return tree[stop].id == focus; } );
	const size_t num = stops.size();

	size_t next = forward ? 0 : num - 1;
	if ( current != stops.end() ) {
		const size_t at = current - stops.begin();
		next = ( at + ( forward ? 1 : num - 1 ) ) % num;
	}
	FocusByKey( stops[next] );
}

void idKit::MoveToNextArea( bool forward ) {
	std::vector<int> stops;
	CollectStops( stops );

	const auto areaOf = [&]( int node ) {
		while ( node != KIT_NO_NODE && tree[node].role != kitRole_t::AREA ) {
			node = tree[node].parent;
		}
		return node;
	};

	// the first stop of each area
	std::vector<int> first;
	int              area = KIT_NO_NODE;
	for ( const int stop : stops ) {
		const int own = areaOf( stop );
		if ( own != KIT_NO_NODE && own != area ) {
			first.push_back( stop );
		}
		area = own;
	}
	if ( first.empty() ) {
		return;
	}

	const int    here = areaOf( tree.Find( focus ) );
	const size_t num = first.size();
	size_t       next = forward ? 0 : num - 1;
	for ( size_t i = 0; i < num; i++ ) {
		if ( areaOf( first[i] ) == here ) {
			next = ( i + ( forward ? 1 : num - 1 ) ) % num;
		}
	}
	FocusByKey( first[next] );
}

/*
================
idKit::MoveInGroup

Returns false if there is no group, or it goes the other way
================
*/
bool idKit::MoveInGroup( const kitEvent_t &next ) {
	const int node = tree.Find( focus );
	const int group = node != KIT_NO_NODE ? GroupOf( node ) : KIT_NO_NODE;
	if ( group == KIT_NO_NODE ) {
		return false;
	}

	std::vector<int> members;
	int              at = 0;
	for ( int i = group; i < tree.Num(); i++ ) {
		if ( tree[i].Has( KIT_FOCUSABLE ) && tree[i].layer == tree[group].layer
			&& GroupOf( i ) == group ) {
			if ( i == node ) {
				at = static_cast<int>( members.size() );
			}
			members.push_back( i );
		}
	}

	const bool     inRow = tree[group].layout.axis == kitAxis_t::X;
	const int      num = static_cast<int>( members.size() );
	const kitKey_t back = inRow ? KIT_KEY_LEFT : KIT_KEY_UP;
	const kitKey_t forth = inRow ? KIT_KEY_RIGHT : KIT_KEY_DOWN;

	if ( next.key == back ) {
		at = ( at + num - 1 ) % num;
	} else if ( next.key == forth ) {
		at = ( at + 1 ) % num;
	} else if ( next.key == KIT_KEY_HOME ) {
		at = 0;
	} else if ( next.key == KIT_KEY_END ) {
		at = num - 1;
	} else {
		return false;
	}
	FocusByKey( members[at] );
	return true;
}

/*
================
idKit::MoveBySight

To the nearest in the direction of the arrow. What is straight ahead beats
what is closer but aside
================
*/
bool idKit::MoveBySight( const kitEvent_t &next ) {
	constexpr float ASIDE = 4.0f;

	const int from = tree.Find( focus );
	if ( from == KIT_NO_NODE ) {
		return false;
	}
	const kitRect_t &start = tree[from].rect;

	std::vector<int> stops;
	CollectStops( stops );

	const auto gap = []( float begin, float end, float otherBegin,
						 float otherEnd ) {
		return std::max( { 0.0f, otherBegin - end, begin - otherEnd } );
	};

	int   best = KIT_NO_NODE;
	float bestCost = 0.0f;
	for ( const int stop : stops ) {
		const kitRect_t &rect = tree[stop].rect;

		float ahead = 0.0f;
		float aside = 0.0f;
		switch ( next.key ) {
			case KIT_KEY_UP: ahead = start.y - rect.Bottom(); break;
			case KIT_KEY_DOWN: ahead = rect.y - start.Bottom(); break;
			case KIT_KEY_LEFT: ahead = start.x - rect.Right(); break;
			case KIT_KEY_RIGHT: ahead = rect.x - start.Right(); break;
			default: return false;
		}
		if ( next.key == KIT_KEY_UP || next.key == KIT_KEY_DOWN ) {
			aside = gap( start.x, start.Right(), rect.x, rect.Right() );
		} else {
			aside = gap( start.y, start.Bottom(), rect.y, rect.Bottom() );
		}

		// of two in line the one whose middle is closer to the line
		const kitVec_t off = rect.Center() - start.Center();
		const bool upright = next.key == KIT_KEY_UP || next.key == KIT_KEY_DOWN;
		const float cost =
			ahead + aside * ASIDE + std::abs( upright ? off.x : off.y ) * 0.1f;
		if ( ahead >= 0.0f && stop != from
			&& ( best == KIT_NO_NODE || cost < bestCost ) ) {
			best = stop;
			bestCost = cost;
		}
	}

	if ( best != KIT_NO_NODE ) {
		FocusByKey( best );
	}
	return best != KIT_NO_NODE;
}

void idKit::ScrollByKey( const kitEvent_t &next ) {
	int node = tree.Find( focus != KIT_NO_ID ? focus : hovered );
	while ( node != KIT_NO_NODE && !tree[node].layout.scrollY ) {
		node = tree[node].parent;
	}
	if ( node == KIT_NO_NODE ) {
		return;
	}

	const float page = tree[node].rect.h - Pixels( theme->rowHeight );
	float      &scroll = memory[tree[node].id].scroll.y;
	switch ( next.key ) {
		case KIT_KEY_PAGE_UP: scroll -= page; break;
		case KIT_KEY_PAGE_DOWN: scroll += page; break;
		case KIT_KEY_HOME: scroll = 0.0f; break;
		case KIT_KEY_END: scroll = tree[node].content.y; break;
		default: return;
	}
	stale = true;
}

/*
================
idKit::DefaultKey

A key that no widget and no shortcut has taken
================
*/
void idKit::DefaultKey( const kitEvent_t &next ) {
	const bool shift = next.modifiers & KIT_SHIFT;
	if ( next.modifiers & ( KIT_CTRL | KIT_ALT ) ) {
		return;
	}

	switch ( next.key ) {
		case KIT_KEY_TAB: MoveFocus( !shift ); break;
		case KIT_KEY_F1 + 5: MoveToNextArea( !shift ); break;
		case KIT_KEY_ESCAPE:
			ClosePopupsOn( static_cast<int>( popups.size() ) - 1 );
			break;

		case KIT_KEY_LEFT:
		case KIT_KEY_RIGHT:
		case KIT_KEY_UP:
		case KIT_KEY_DOWN:
			if ( !MoveInGroup( next ) ) {
				MoveBySight( next );
			}
			break;

		case KIT_KEY_HOME:
		case KIT_KEY_END:
			if ( !MoveInGroup( next ) ) {
				ScrollByKey( next );
			}
			break;

		default: ScrollByKey( next ); break;
	}
}

/*
================
idKit::RevealWanted

After a layout. The scrolling is done by the next one
================
*/
void idKit::RevealWanted() {
	const int wanted = tree.Find( std::exchange( reveal, KIT_NO_ID ) );
	if ( wanted == KIT_NO_NODE ) {
		return;
	}
	kitRect_t rect = tree[wanted].rect;

	for ( int i = tree[wanted].parent; i != KIT_NO_NODE; i = tree[i].parent ) {
		const kitNode_t &node = tree[i];
		if ( !node.layout.scrollX && !node.layout.scrollY ) {
			continue;
		}

		// how far it has to move to be inside, its start first of all
		const auto missing = []( float begin, float end, float first,
								 float last ) {
			if ( begin < first ) {
				return begin - first;
			}
			return std::min( begin - first, std::max( 0.0f, end - last ) );
		};
		kitVec_t by;
		if ( node.layout.scrollX ) {
			by.x =
				missing( rect.x, rect.Right(), node.rect.x, node.rect.Right() );
		}
		if ( node.layout.scrollY ) {
			by.y = missing(
				rect.y, rect.Bottom(), node.rect.y, node.rect.Bottom() );
		}

		if ( by != kitVec_t{} ) {
			kitVec_t &scroll = memory[node.id].scroll;
			scroll = scroll + by;
			rect.x -= by.x;
			rect.y -= by.y;
			stale = true;
		}
	}
}
