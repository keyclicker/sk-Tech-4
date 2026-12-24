// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "EditMapParser.h"

/*
==============================================================================

    The lexer of the decl manager, with places

    What it can't read is no error: it stops there, as the engine does. The
    text has to stay as long as this does.

==============================================================================
*/

class idEditLexer {
public:
	idEditLexer( const std::string &text, size_t begin, size_t end )
		: begin( begin ),
		  end( end ),
		  src( DECL_LEXER_FLAGS | LEXFL_NOERRORS | LEXFL_NOWARNINGS ) {
		src.LoadMemory( text.data() + begin, end - begin, "text" );
	}

	// the text goes on behind the end, this doesn't
	bool Read( idToken &token ) {
		return src.ReadToken( &token ) && End() <= end;
	}
	bool ReadOnLine( idToken &token ) {
		return src.ReadTokenOnLine( &token ) && End() <= end;
	}
	void Unread( const idToken &token ) { src.UnreadToken( &token ); }

	bool SkipBraces( bool isOpen ) { return src.SkipBracedSection( !isOpen ); }
	void SkipLine() { src.SkipRestOfLine(); }

	static bool IsSign( const idToken &token, char sign ) {
		return token.type == TT_PUNCTUATION && token.Length() == 1
			&& token[0] == sign;
	}

	// it met something that it can't read, and stopped there
	bool IsStuck() const { return src.HadError(); }

	// of the token that was read last
	mapRange_t Range() const {
		return { begin + src.GetLastWhiteSpaceEnd(), End() };
	}
	size_t End() const {
		return begin + const_cast<idLexer &>( src ).GetFileOffset();
	}

private:
	size_t  begin;
	size_t  end;
	idLexer src;
};
