// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitRobot.h"

#include <cstdlib>
#include <utility>

constexpr idKitRobot::result_t DONE = {};

const kitNode_t *idKitRobot::Find( std::string_view path ) const {
	const int node = ui.Tree().Find( path );
	return node != KIT_NO_NODE ? &ui.Tree()[node] : nullptr;
}

void idKitRobot::Send( kitEvent_t event ) {
	ui.Event( std::move( event ) );
	ui.Frame( program );
}

// where to press a widget, after scrolling to it
std::expected<kitVec_t, std::string> idKitRobot::PointOf(
	std::string_view path ) {
	ui.Frame( program );
	const kitNode_t *node = Find( path );
	if ( !node ) {
		return std::unexpected( "there is no \"" + std::string( path ) + "\"" );
	}

	ui.Reveal( node->id );
	ui.Invalidate();
	ui.Frame( program );

	node = Find( path );
	if ( !node ) {
		return std::unexpected( "\"" + std::string( path ) + "\" is gone" );
	}

	// the middle of what can be seen of it
	kitRect_t seen = node->rect;
	if ( node->parent != KIT_NO_NODE && !node->Has( KIT_FLOAT ) ) {
		seen = seen.Intersect( ui.Tree()[node->parent].clip );
	}
	if ( seen.IsEmpty() ) {
		return std::unexpected(
			"\"" + std::string( path ) + "\" can't be seen" );
	}
	const kitVec_t center = seen.Center();
	return kitVec_t{ std::floor( center.x ), std::floor( center.y ) };
}

/*
==============================================================================

    Mouse and keyboard

==============================================================================
*/

void idKitRobot::Press( kitVec_t point, kitButton_t button, int clicks ) {
	Send( { .type = kitEventType_t::MOUSE_MOVE, .position = point } );

	for ( int i = 1; i <= clicks; i++ ) {
		Send( { .type = kitEventType_t::MOUSE_DOWN,
			.position = point,
			.button = button,
			.clicks = i } );
		Send( { .type = kitEventType_t::MOUSE_UP,
			.position = point,
			.button = button,
			.clicks = i } );
	}
}

idKitRobot::result_t idKitRobot::Hover( std::string_view path ) {
	return PointOf( path ).transform( [&]( kitVec_t point ) {
		Send( { .type = kitEventType_t::MOUSE_MOVE, .position = point } );
	} );
}

idKitRobot::result_t idKitRobot::Click( std::string_view path, int clicks ) {
	return PointOf( path ).transform(
		[&]( kitVec_t point ) { Press( point, kitButton_t::LEFT, clicks ); } );
}

idKitRobot::result_t idKitRobot::Menu( std::string_view path ) {
	return PointOf( path ).transform(
		[&]( kitVec_t point ) { Press( point, kitButton_t::RIGHT, 1 ); } );
}

idKitRobot::result_t idKitRobot::Drag( std::string_view path, kitVec_t by ) {
	return PointOf( path ).transform( [&]( kitVec_t point ) {
		Send( { .type = kitEventType_t::MOUSE_MOVE, .position = point } );
		Send( { .type = kitEventType_t::MOUSE_DOWN, .position = point } );
		Send( { .type = kitEventType_t::MOUSE_MOVE, .position = point + by } );
		Send( { .type = kitEventType_t::MOUSE_UP, .position = point + by } );
	} );
}

idKitRobot::result_t idKitRobot::Scroll( std::string_view path, float lines ) {
	return PointOf( path ).transform( [&]( kitVec_t point ) {
		Send( { .type = kitEventType_t::WHEEL,
			.position = point,
			.wheel = { 0.0f, lines } } );
	} );
}

idKitRobot::result_t idKitRobot::Type( std::string_view text ) {
	Send( { .type = kitEventType_t::TEXT, .text = std::string( text ) } );
	return DONE;
}

idKitRobot::result_t idKitRobot::Key( std::string_view name ) {
	static constexpr std::pair<std::string_view, uint16_t> KEYS[] = {
		{ "space", KIT_KEY_SPACE },
		{ "enter", KIT_KEY_ENTER },
		{ "escape", KIT_KEY_ESCAPE },
		{ "tab", KIT_KEY_TAB },
		{ "backspace", KIT_KEY_BACKSPACE },
		{ "delete", KIT_KEY_DELETE },
		{ "left", KIT_KEY_LEFT },
		{ "right", KIT_KEY_RIGHT },
		{ "up", KIT_KEY_UP },
		{ "down", KIT_KEY_DOWN },
		{ "home", KIT_KEY_HOME },
		{ "end", KIT_KEY_END },
		{ "pageup", KIT_KEY_PAGE_UP },
		{ "pagedown", KIT_KEY_PAGE_DOWN },
		{ "menu", KIT_KEY_MENU },
	};
	static constexpr std::pair<std::string_view, uint8_t> MODIFIERS[] = {
		{ "ctrl+", KIT_CTRL },
		{ "shift+", KIT_SHIFT },
		{ "alt+", KIT_ALT },
	};

	std::string_view key = name;
	kitEvent_t       event = { .type = kitEventType_t::KEY_DOWN };

	for ( bool found = true; found; ) {
		found = false;
		for ( const auto &[prefix, modifier] : MODIFIERS ) {
			if ( key.starts_with( prefix ) ) {
				key.remove_prefix( prefix.size() );
				event.modifiers |= modifier;
				found = true;
			}
		}
	}

	for ( const auto &[known, code] : KEYS ) {
		if ( key == known ) {
			event.key = code;
		}
	}
	if ( key.size() == 1 ) {
		const char c = key[0];
		event.key = static_cast<uint16_t>( c >= 'a' && c <= 'z' ? c - 32 : c );
	} else if ( key.starts_with( 'F' ) ) {
		const int number = atoi( std::string( key.substr( 1 ) ).c_str() );
		if ( number >= 1 && number <= 12 ) {
			event.key = static_cast<uint16_t>( KIT_KEY_F1 + number - 1 );
		}
	}

	if ( event.key == KIT_KEY_NONE ) {
		return std::unexpected(
			"there is no key \"" + std::string( name ) + "\"" );
	}
	Send( std::move( event ) );
	return DONE;
}

/*
==============================================================================

    Scripts

==============================================================================
*/

// takes the last word off the line, as a number
static float TakeNumber( std::string_view &line ) {
	const size_t space = line.rfind( ' ' );
	if ( space == std::string_view::npos ) {
		return 0.0f;
	}
	const std::string word( line.substr( space + 1 ) );
	line = line.substr( 0, space );
	return strtof( word.c_str(), nullptr );
}

idKitRobot::result_t idKitRobot::Do( std::string_view line ) {
	const auto takes = [&]( std::string_view command ) {
		if ( !line.starts_with( command )
			|| !line.substr( command.size() ).starts_with( ' ' ) ) {
			return false;
		}
		line.remove_prefix( command.size() + 1 );
		return true;
	};

	if ( takes( "click" ) ) {
		return Click( line );
	}
	if ( takes( "double click" ) ) {
		return Click( line, 2 );
	}
	if ( takes( "menu" ) ) {
		return Menu( line );
	}
	if ( takes( "hover" ) ) {
		return Hover( line );
	}
	if ( takes( "drag" ) ) {
		const float y = TakeNumber( line );
		const float x = TakeNumber( line );
		return Drag( line, { x, y } );
	}
	if ( takes( "scroll" ) ) {
		const float lines = TakeNumber( line );
		return Scroll( line, lines );
	}
	if ( takes( "key" ) ) {
		return Key( line );
	}
	if ( takes( "type" ) ) {
		return Type( line );
	}
	return std::unexpected( "what is \"" + std::string( line ) + "\" to do?" );
}
