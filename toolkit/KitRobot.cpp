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
	if ( event.type >= kitEventType_t::MOUSE_MOVE
		&& event.type <= kitEventType_t::WHEEL ) {
		event.modifiers |= modifiers;
		mouse = event.position;
	}
	ui.Event( std::move( event ) );
	ui.Frame( program );
}

// "Camera @ 0.5 0.25" is a path and a place in it, as a part of its size
static std::string_view TakePlace( std::string_view path, kitVec_t &place ) {
	const size_t at = path.rfind( " @ " );
	if ( at == std::string_view::npos ) {
		return path;
	}
	const std::string words( path.substr( at + 3 ) );
	char             *end = nullptr;
	place.x = strtof( words.c_str(), &end );
	place.y = strtof( end, nullptr );
	return path.substr( 0, at );
}

// where to press a widget, after scrolling to it
std::expected<kitVec_t, std::string> idKitRobot::PointOf(
	std::string_view path ) {
	kitVec_t place = { 0.5f, 0.5f };
	path = TakePlace( path, place );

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

	// in what can be seen of it, the middle usually
	kitRect_t seen = node->rect;
	if ( node->parent != KIT_NO_NODE && !node->Has( KIT_FLOAT ) ) {
		seen = seen.Intersect( ui.Tree()[node->parent].clip );
	}
	if ( seen.IsEmpty() ) {
		return std::unexpected(
			"\"" + std::string( path ) + "\" can't be seen" );
	}
	return kitVec_t{ std::floor( seen.x + seen.w * place.x ),
		std::floor( seen.y + seen.h * place.y ) };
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

idKitRobot::result_t idKitRobot::PressOn(
	std::string_view path, kitButton_t button ) {
	return PointOf( path ).transform( [&]( kitVec_t point ) {
		pressed = button;
		Send( { .type = kitEventType_t::MOUSE_MOVE, .position = point } );
		Send( { .type = kitEventType_t::MOUSE_DOWN,
			.position = point,
			.button = button } );
	} );
}

idKitRobot::result_t idKitRobot::MoveTo( std::string_view path ) {
	return Hover( path );
}

idKitRobot::result_t idKitRobot::Release() {
	Send( { .type = kitEventType_t::MOUSE_UP,
		.position = mouse,
		.button = pressed } );
	return DONE;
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

// takes "ctrl+" and others off the start
static uint8_t TakeModifiers( std::string_view &words ) {
	static constexpr std::pair<std::string_view, uint8_t> MODIFIERS[] = {
		{ "ctrl+", KIT_CTRL },
		{ "shift+", KIT_SHIFT },
		{ "alt+", KIT_ALT },
	};

	uint8_t modifiers = 0;
	for ( bool found = true; found; ) {
		found = false;
		for ( const auto &[prefix, modifier] : MODIFIERS ) {
			if ( words.starts_with( prefix ) ) {
				words.remove_prefix( prefix.size() );
				modifiers |= modifier;
				found = true;
			}
		}
	}
	return modifiers;
}

// "ctrl+shift+Z" as an event, without a key if there is none
static kitEvent_t KeyNamed( std::string_view name ) {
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

	kitEvent_t event = { .type = kitEventType_t::KEY_DOWN,
		.modifiers = TakeModifiers( name ) };

	for ( const auto &[known, code] : KEYS ) {
		if ( name == known ) {
			event.key = code;
		}
	}
	if ( name.size() == 1 ) {
		const char c = name[0];
		event.key = static_cast<uint16_t>( c >= 'a' && c <= 'z' ? c - 32 : c );
	} else if ( name.starts_with( 'F' ) ) {
		const int number = atoi( std::string( name.substr( 1 ) ).c_str() );
		if ( number >= 1 && number <= 12 ) {
			event.key = static_cast<uint16_t>( KIT_KEY_F1 + number - 1 );
		}
	}

	return event;
}

static std::unexpected<std::string> NoKey( std::string_view name ) {
	return std::unexpected( "there is no key \"" + std::string( name ) + "\"" );
}

idKitRobot::result_t idKitRobot::Key( std::string_view name ) {
	kitEvent_t event = KeyNamed( name );
	if ( event.key == KIT_KEY_NONE ) {
		return NoKey( name );
	}

	kitEvent_t up = event;
	up.type = kitEventType_t::KEY_UP;
	Send( std::move( event ) );
	Send( std::move( up ) );
	return DONE;
}

idKitRobot::result_t idKitRobot::Hold( std::string_view name, bool down ) {
	kitEvent_t event = KeyNamed( name );
	if ( event.key == KIT_KEY_NONE ) {
		return NoKey( name );
	}

	event.type = down ? kitEventType_t::KEY_DOWN : kitEventType_t::KEY_UP;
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
	modifiers = TakeModifiers( line );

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
	if ( takes( "press right" ) ) {
		return PressOn( line, kitButton_t::RIGHT );
	}
	if ( takes( "press middle" ) ) {
		return PressOn( line, kitButton_t::MIDDLE );
	}
	if ( takes( "press" ) ) {
		return PressOn( line, kitButton_t::LEFT );
	}
	if ( takes( "move" ) ) {
		return MoveTo( line );
	}
	if ( line == "release" ) {
		return Release();
	}
	if ( takes( "hold" ) ) {
		return Hold( line, true );
	}
	if ( takes( "let" ) ) {
		return Hold( line, false );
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
