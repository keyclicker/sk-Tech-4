// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <string_view>
#include <vector>

#include "ArbTranslator.h"

namespace arb {

enum class TokenKind {
	Name, // identifiers, keywords and texture targets like 2D
	Integer,
	Float,
	Symbol, // one punctuation character
	Range,  // ..
	End     // the END keyword, always last
};

// The text points into the source passed to Tokenize.
struct Token {
	TokenKind        kind = TokenKind::End;
	std::string_view text;
	int              line = 0;

	bool IsSymbol( char symbol ) const {
		return kind == TokenKind::Symbol && text.front() == symbol;
	}

	bool IsName( std::string_view name ) const {
		return kind == TokenKind::Name && text == name;
	}
};

// Split the program of the given stage into tokens. Everything before its
// header and after its END is skipped.
std::expected<std::vector<Token>, Error> Tokenize(
	std::string_view source, Stage stage );

} // namespace arb
