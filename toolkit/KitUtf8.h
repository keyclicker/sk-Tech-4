// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

/*
==============================================================================

    Text is UTF-8 everywhere in the toolkit

    A position in a text is an offset in bytes. The functions that move one
    never stop inside of a character, nor between a letter and the accents
    that are put on it.

==============================================================================
*/

// The character at a position, which moves behind it. A byte that is no
// UTF-8 becomes U+FFFD
char32_t KitUtf8_Decode( std::string_view text, size_t &position );

void KitUtf8_Append( std::string &text, char32_t character );

size_t KitUtf8_Next( std::string_view text, size_t position );
size_t KitUtf8_Previous( std::string_view text, size_t position );

// The start of the next or this word, as ctrl and an arrow key go
size_t KitUtf8_NextWord( std::string_view text, size_t position );
size_t KitUtf8_PreviousWord( std::string_view text, size_t position );

// The word, or what is between two words, that a double click selects
struct kitTextRange_t {
	size_t begin = 0;
	size_t end = 0;
};
kitTextRange_t KitUtf8_WordAt( std::string_view text, size_t position );
