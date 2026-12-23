// SPDX-License-Identifier: GPL-3.0-or-later
//
// Translates every ARB program in the directory ARB_TEST_GLPROGS names.
// Skipped without it.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <print>
#include <string>

#include "ArbTranslator.h"

namespace {

constexpr int SKIPPED = 77;

// Returns whether everything in the text translates.
bool Translates( const std::string &name, const std::string &text ) {
	const bool hasVertex = text.contains( "!!ARBvp1.0" );
	const bool hasFragment = text.contains( "!!ARBfp1.0" );

	const auto check = [&]( const auto &result ) {
		if ( result ) {
			return true;
		}

		std::println(
			"{}:{}: {}", name, result.error().line, result.error().message );
		return false;
	};

	if ( hasVertex && hasFragment ) {
		return check( arb::TranslatePair( text, text ) );
	}

	return hasVertex ? check( arb::TranslateVertex( text ) )
					 : check( arb::TranslateFragment( text ) );
}

} // namespace

int main() {
	const char *directory = std::getenv( "ARB_TEST_GLPROGS" );

	if ( !directory ) {
		std::println( "ARB_TEST_GLPROGS is not set" );
		return SKIPPED;
	}

	int total = 0;
	int failed = 0;

	for ( const auto &entry :
		std::filesystem::directory_iterator( directory ) ) {
		std::ifstream     file( entry.path(), std::ios::binary );
		const std::string text( std::istreambuf_iterator<char>( file ), {} );

		if ( !text.contains( "!!ARB" ) ) {
			continue;
		}

		total++;
		failed += !Translates( entry.path().filename().string(), text );
	}

	std::println( "{} of {} files translate", total - failed, total );
	return total > 0 && failed == 0 ? 0 : 1;
}
