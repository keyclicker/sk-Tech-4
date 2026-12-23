// SPDX-License-Identifier: GPL-3.0-or-later

#include "ArbLexer.h"

#include <algorithm>
#include <format>

namespace arb {

namespace {

// Don't use <cctype>: it depends on the locale.
constexpr bool IsDigit( char c ) {
	return c >= '0' && c <= '9';
}

constexpr bool IsNameStart( char c ) {
	return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' )
		|| c == '_' || c == '$';
}

constexpr bool IsNameCharacter( char c ) {
	return IsNameStart( c ) || IsDigit( c );
}

constexpr bool IsSpace( char c ) {
	return c == ' ' || ( c >= '\t' && c <= '\r' );
}

class idArbLexer {
public:
							idArbLexer( std::string_view source, Stage stage )
								: source( source ), stage( stage ) {}

	std::expected<std::vector<Token>, Error> Run();

private:
	std::string_view		source;
	Stage					stage;
	std::size_t				offset = 0;
	int						line = 1;

	bool					SkipToHeader();
	void					SkipSpace();
	Token					Next();

	TokenKind				ScanNumber();
	void					ScanDigits();

	// the character that far ahead, 0 behind the end
	char					Peek( std::size_t distance = 0 ) const {
		const std::size_t i = offset + distance;
		return i < source.size() ? source[i] : '\0';
	}

	std::unexpected<Error>	Fail( std::string message ) const {
		return std::unexpected( Error { stage, line, std::move( message ) } );
	}
};

std::expected<std::vector<Token>, Error> idArbLexer::Run() {
	constexpr std::string_view SYMBOLS = ".,;=+-[]{}";

	if ( !SkipToHeader() ) {
		return Fail( std::format( "no {} program header",
			stage == Stage::Vertex ? "!!ARBvp1.0" : "!!ARBfp1.0" ) );
	}

	std::vector<Token> tokens;

	for ( ;; ) {
		SkipSpace();

		if ( offset == source.size() ) {
			return Fail( "missing END" );
		}

		const char c = Peek();

		if ( !IsNameCharacter( c ) && !SYMBOLS.contains( c ) ) {
			return Fail( c >= ' ' && c <= '~'
				? std::format( "unexpected character '{}'", c )
				: std::format( "unexpected byte {:#04x}",
					static_cast<unsigned char>( c ) ) );
		}

		tokens.push_back( Next() );

		if ( tokens.back().kind == TokenKind::End ) {
			return tokens;
		}
	}
}

/*
The engine searches for the header anywhere in the file, comments
included, so do the same.
*/
bool idArbLexer::SkipToHeader() {
	const std::string_view header =
		stage == Stage::Vertex ? "!!ARBvp1.0" : "!!ARBfp1.0";
	const std::size_t start = source.find( header );

	if ( start == std::string_view::npos ) {
		return false;
	}

	line += static_cast<int>(
		std::ranges::count( source.substr( 0, start ), '\n' ) );
	offset = start + header.size();
	return true;
}

// Skip whitespace and comments.
void idArbLexer::SkipSpace() {
	bool comment = false;

	for ( ; offset < source.size(); offset++ ) {
		const char c = source[offset];

		if ( c == '\n' || c == '\r' ) {
			comment = false;
		} else if ( c == '#' ) {
			comment = true;
		} else if ( !comment && !IsSpace( c ) ) {
			return;
		}

		line += c == '\n';
	}
}

Token idArbLexer::Next() {
	const std::size_t start = offset;
	TokenKind kind = TokenKind::Symbol;

	if ( IsNameStart( Peek() ) ) {
		while ( IsNameCharacter( Peek() ) ) {
			offset++;
		}

		kind = TokenKind::Name;
	} else if ( IsDigit( Peek() )
			|| ( Peek() == '.' && IsDigit( Peek( 1 ) ) ) ) {
		kind = ScanNumber();
	} else if ( Peek() == '.' && Peek( 1 ) == '.' ) {
		offset += 2;
		kind = TokenKind::Range;
	} else {
		offset++;
	}

	const std::string_view text = source.substr( start, offset - start );

	if ( kind == TokenKind::Name && text == "END" ) {
		kind = TokenKind::End;
	}

	return { kind, text, line };
}

/*
Two things start like a number and are not one: the texture targets 1D, 2D
and 3D, and the integer before the dots of a range, as in [0..3].
*/
TokenKind idArbLexer::ScanNumber() {
	TokenKind kind = TokenKind::Integer;

	ScanDigits();

	if ( Peek() == 'D' && !IsNameCharacter( Peek( 1 ) ) ) {
		offset++;
		return TokenKind::Name;
	}

	if ( Peek() == '.' && Peek( 1 ) != '.' ) {
		offset++;
		ScanDigits();
		kind = TokenKind::Float;
	}

	// exponent, only if digits follow
	if ( Peek() == 'e' || Peek() == 'E' ) {
		const bool isSigned = Peek( 1 ) == '+' || Peek( 1 ) == '-';

		if ( IsDigit( Peek( isSigned ? 2 : 1 ) ) ) {
			offset += isSigned ? 2 : 1;
			ScanDigits();
			kind = TokenKind::Float;
		}
	}

	return kind;
}

void idArbLexer::ScanDigits() {
	while ( IsDigit( Peek() ) ) {
		offset++;
	}
}

}  // namespace

std::expected<std::vector<Token>, Error> Tokenize(
		std::string_view source, Stage stage ) {
	return idArbLexer( source, stage ).Run();
}

}  // namespace arb
