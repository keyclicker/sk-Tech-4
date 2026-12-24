// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitUtf8.h"

constexpr char32_t REPLACEMENT = 0xfffd;

/*
================
KitUtf8_Decode
================
*/
char32_t KitUtf8_Decode( std::string_view text, size_t &position ) {
	const auto byte = [&]( size_t at ) {
		return static_cast<unsigned char>( text[at] );
	};

	const unsigned char first = byte( position++ );
	if ( first < 0x80 ) {
		return first;
	}

	int      length = 0;
	char32_t character = 0;
	char32_t smallest = 0; // a longer spelling than needed is not allowed

	if ( ( first & 0xe0 ) == 0xc0 ) {
		length = 1;
		character = first & 0x1f;
		smallest = 0x80;
	} else if ( ( first & 0xf0 ) == 0xe0 ) {
		length = 2;
		character = first & 0x0f;
		smallest = 0x800;
	} else if ( ( first & 0xf8 ) == 0xf0 ) {
		length = 3;
		character = first & 0x07;
		smallest = 0x10000;
	} else {
		return REPLACEMENT;
	}

	size_t at = position;
	for ( int i = 0; i < length; i++, at++ ) {
		if ( at >= text.size() || ( byte( at ) & 0xc0 ) != 0x80 ) {
			return REPLACEMENT;
		}
		character = character << 6 | ( byte( at ) & 0x3f );
	}

	const bool surrogate = character >= 0xd800 && character < 0xe000;
	if ( character < smallest || character > 0x10ffff || surrogate ) {
		return REPLACEMENT;
	}

	position = at;
	return character;
}

/*
================
KitUtf8_Append
================
*/
void KitUtf8_Append( std::string &text, char32_t character ) {
	const auto tail = [&]( int shift ) {
		text += static_cast<char>( 0x80 | ( character >> shift & 0x3f ) );
	};

	if ( character < 0x80 ) {
		text += static_cast<char>( character );
	} else if ( character < 0x800 ) {
		text += static_cast<char>( 0xc0 | character >> 6 );
		tail( 0 );
	} else if ( character < 0x10000 ) {
		text += static_cast<char>( 0xe0 | character >> 12 );
		tail( 6 );
		tail( 0 );
	} else {
		text += static_cast<char>( 0xf0 | character >> 18 );
		tail( 12 );
		tail( 6 );
		tail( 0 );
	}
}

/*
==============================================================================

    Moving

==============================================================================
*/

// put on the letter before it
static bool IsAccent( char32_t character ) {
	return character >= 0x300 && character < 0x370;
}

static bool IsWordCharacter( char32_t character ) {
	if ( character < 0x80 ) {
		return ( character >= '0' && character <= '9' )
			|| ( character >= 'A' && character <= 'Z' )
			|| ( character >= 'a' && character <= 'z' ) || character == '_';
	}

	// quotes, dashes, arrows, signs of money and the like
	const bool sign = character < 0xc0 || character == 0xd7 || character == 0xf7
		|| ( character >= 0x2000 && character < 0x2c00 )
		|| ( character >= 0x3000 && character < 0x3040 );
	return !sign;
}

static bool IsSpace( char32_t character ) {
	return character == ' ' || character == '\t' || character == '\n'
		|| character == 0xa0;
}

enum class kitCharacter_t {
	SPACE,
	SIGN,
	WORD
};

static kitCharacter_t KindAt( std::string_view text, size_t position ) {
	const char32_t character = KitUtf8_Decode( text, position );

	if ( IsSpace( character ) ) {
		return kitCharacter_t::SPACE;
	}
	return IsWordCharacter( character ) ? kitCharacter_t::WORD
										: kitCharacter_t::SIGN;
}

size_t KitUtf8_Next( std::string_view text, size_t position ) {
	if ( position >= text.size() ) {
		return text.size();
	}
	KitUtf8_Decode( text, position );

	while ( position < text.size() ) {
		size_t after = position;
		if ( !IsAccent( KitUtf8_Decode( text, after ) ) ) {
			break;
		}
		position = after;
	}
	return position;
}

size_t KitUtf8_Previous( std::string_view text, size_t position ) {
	position = std::min( position, text.size() );

	while ( position > 0 ) {
		// back to the first byte of a character, of at most four
		size_t start = position - 1;
		while ( start > 0 && position - start < 4
			&& ( static_cast<unsigned char>( text[start] ) & 0xc0 ) == 0x80 ) {
			start--;
		}

		// broken text is walked byte by byte
		size_t         after = start;
		const char32_t character = KitUtf8_Decode( text, after );
		position = after == position ? start : position - 1;

		if ( !IsAccent( character ) ) {
			break;
		}
	}
	return position;
}

size_t KitUtf8_NextWord( std::string_view text, size_t position ) {
	if ( position >= text.size() ) {
		return text.size();
	}

	const kitCharacter_t kind = KindAt( text, position );
	while ( position < text.size() && KindAt( text, position ) == kind ) {
		position = KitUtf8_Next( text, position );
	}
	while ( position < text.size()
		&& KindAt( text, position ) == kitCharacter_t::SPACE ) {
		position = KitUtf8_Next( text, position );
	}
	return position;
}

size_t KitUtf8_PreviousWord( std::string_view text, size_t position ) {
	const auto before = [&]() {
		return KindAt( text, KitUtf8_Previous( text, position ) );
	};

	while ( position > 0 && before() == kitCharacter_t::SPACE ) {
		position = KitUtf8_Previous( text, position );
	}
	if ( position == 0 ) {
		return 0;
	}

	const kitCharacter_t kind = before();
	while ( position > 0 && before() == kind ) {
		position = KitUtf8_Previous( text, position );
	}
	return position;
}

kitTextRange_t KitUtf8_WordAt( std::string_view text, size_t position ) {
	if ( text.empty() ) {
		return {};
	}
	if ( position >= text.size() ) {
		position = KitUtf8_Previous( text, text.size() );
	}

	const kitCharacter_t kind = KindAt( text, position );
	kitTextRange_t       word = { position, position };

	while ( word.begin > 0
		&& KindAt( text, KitUtf8_Previous( text, word.begin ) ) == kind ) {
		word.begin = KitUtf8_Previous( text, word.begin );
	}
	while ( word.end < text.size() && KindAt( text, word.end ) == kind ) {
		word.end = KitUtf8_Next( text, word.end );
	}
	return word;
}
