// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitTheme.h"

#include <algorithm>
#include <cmath>

/*
================
KitTheme_Dark

Painted steel in a badly lit hall, with the yellow of its warning signs
================
*/
const kitTheme_t &KitTheme_Dark() {
	static constexpr kitTheme_t THEME = {
		.name = "Foundry",

		.ground = kitColor_t::Hex( 0x121615 ),
		.panel = kitColor_t::Hex( 0x272d2b ),
		.header = kitColor_t::Hex( 0x313936 ),
		.popup = kitColor_t::Hex( 0x1d2220 ),
		.field = kitColor_t::Hex( 0x191e1c ),
		.fieldHover = kitColor_t::Hex( 0x202624 ),
		.button = kitColor_t::Hex( 0x3f4945 ),
		.buttonHover = kitColor_t::Hex( 0x4d5953 ),
		.buttonHeld = kitColor_t::Hex( 0x333b38 ),

		.line = kitColor_t::Hex( 0x4a5550 ),
		.rule = kitColor_t::Hex( 0x353d3a ),
		.shadow = kitColor_t::Hex( 0x000000 ).WithAlpha( 130 ),

		.text = kitColor_t::Hex( 0xe4e8e0 ),
		.muted = kitColor_t::Hex( 0xa7b1a9 ),
		.disabled = kitColor_t::Hex( 0x7c8781 ),

		.accent = kitColor_t::Hex( 0xe3ab3d ),
		.accentHover = kitColor_t::Hex( 0xf0bd57 ),
		.accentInk = kitColor_t::Hex( 0x1b1507 ),
		.chosen = kitColor_t::Hex( 0x5c4d25 ),
		.chosenInk = kitColor_t::Hex( 0xfaf1da ),
		.focus = kitColor_t::Hex( 0xffcf6b ),

		.good = kitColor_t::Hex( 0x86c48b ),
		.bad = kitColor_t::Hex( 0xf08a72 ),
	};
	return THEME;
}

/*
================
KitTheme_Light

The same steel in daylight
================
*/
const kitTheme_t &KitTheme_Light() {
	static constexpr kitTheme_t THEME = {
		.name = "Daylight",

		.ground = kitColor_t::Hex( 0x98a19b ),
		.panel = kitColor_t::Hex( 0xd3d8d3 ),
		.header = kitColor_t::Hex( 0xc2c9c3 ),
		.popup = kitColor_t::Hex( 0xe9ece8 ),
		.field = kitColor_t::Hex( 0xf3f5f2 ),
		.fieldHover = kitColor_t::Hex( 0xfcfdfc ),
		.button = kitColor_t::Hex( 0xe6eae6 ),
		.buttonHover = kitColor_t::Hex( 0xf7f9f7 ),
		.buttonHeld = kitColor_t::Hex( 0xb9c1bb ),

		.line = kitColor_t::Hex( 0x8b958e ),
		.rule = kitColor_t::Hex( 0xbcc4be ),
		.shadow = kitColor_t::Hex( 0x1d2420 ).WithAlpha( 70 ),

		.text = kitColor_t::Hex( 0x161a18 ),
		.muted = kitColor_t::Hex( 0x465049 ),
		.disabled = kitColor_t::Hex( 0x717b74 ),

		.accent = kitColor_t::Hex( 0xe2a62f ),
		.accentHover = kitColor_t::Hex( 0xeeb84c ),
		.accentInk = kitColor_t::Hex( 0x1b1507 ),
		.chosen = kitColor_t::Hex( 0xf0d79b ),
		.chosenInk = kitColor_t::Hex( 0x1b1507 ),
		.focus = kitColor_t::Hex( 0x7c5300 ),

		.good = kitColor_t::Hex( 0x1d5c2b ),
		.bad = kitColor_t::Hex( 0x9c2412 ),
	};
	return THEME;
}

std::span<const kitThemeColor_t> KitTheme_Colors() {
	static constexpr kitThemeColor_t COLORS[] = {
		{ "ground", &kitTheme_t::ground },
		{ "panel", &kitTheme_t::panel },
		{ "header", &kitTheme_t::header },
		{ "popup", &kitTheme_t::popup },
		{ "field", &kitTheme_t::field },
		{ "fieldHover", &kitTheme_t::fieldHover },
		{ "button", &kitTheme_t::button },
		{ "buttonHover", &kitTheme_t::buttonHover },
		{ "buttonHeld", &kitTheme_t::buttonHeld },
		{ "line", &kitTheme_t::line },
		{ "rule", &kitTheme_t::rule },
		{ "shadow", &kitTheme_t::shadow },
		{ "text", &kitTheme_t::text },
		{ "muted", &kitTheme_t::muted },
		{ "disabled", &kitTheme_t::disabled },
		{ "accent", &kitTheme_t::accent },
		{ "accentHover", &kitTheme_t::accentHover },
		{ "accentInk", &kitTheme_t::accentInk },
		{ "chosen", &kitTheme_t::chosen },
		{ "chosenInk", &kitTheme_t::chosenInk },
		{ "focus", &kitTheme_t::focus },
		{ "good", &kitTheme_t::good },
		{ "bad", &kitTheme_t::bad },
	};
	return COLORS;
}

static float Luminance( kitColor_t color ) {
	const auto linear = []( uint8_t byte ) {
		const float value = static_cast<float>( byte ) / 255.0f;
		return value <= 0.04045f
			? value / 12.92f
			: std::pow( ( value + 0.055f ) / 1.055f, 2.4f );
	};
	return 0.2126f * linear( color.r ) + 0.7152f * linear( color.g )
		+ 0.0722f * linear( color.b );
}

float KitTheme_Contrast( kitColor_t a, kitColor_t b ) {
	const auto [dark, light] =
		std::minmax( { Luminance( a ), Luminance( b ) } );
	return ( light + 0.05f ) / ( dark + 0.05f );
}
