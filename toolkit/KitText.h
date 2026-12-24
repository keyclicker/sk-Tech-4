// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/*
==============================================================================

    How wide a text is

    The layout asks for that and nothing else about fonts. idKitFonts answers
    from real ones, a test can say that every character has 8 pixels.

==============================================================================
*/

enum class kitFace_t : uint8_t {
	TEXT,
	STRONG,
	MONO,
	COUNT
};

struct kitTextStyle_t {
	kitFace_t face = kitFace_t::TEXT;
	float     size = 0.0f; // pixels, of what a font calls an em

	friend bool operator==( kitTextStyle_t, kitTextStyle_t ) = default;
};

class idKitTextSource {
public:
	virtual ~idKitTextSource() = default;

	virtual float Width( std::string_view text, kitTextStyle_t style ) = 0;

	// whole pixels from one line to the next
	virtual float LineHeight( kitTextStyle_t style ) = 0;

	// Where a caret stands before each byte of the text, and behind the last.
	// Valid until the next call
	virtual std::span<const float> Carets(
		std::string_view text, kitTextStyle_t style ) = 0;
};

// The lines of a text that is broken at spaces to fit a width, and at every
// '\n'. A word that is too long is broken anywhere
std::vector<std::string_view> KitText_Wrap( idKitTextSource &source,
	std::string_view text, kitTextStyle_t style, float width );

// The text, or its beginning and an ellipsis if it is too wide
std::string KitText_Elide( idKitTextSource &source, std::string_view text,
	kitTextStyle_t style, float width );

// The position in the text that is nearest to x
size_t KitText_Hit( idKitTextSource &source, std::string_view text,
	kitTextStyle_t style, float x );
