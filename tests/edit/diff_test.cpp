// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include <random>

#include "../../edit/EditDiff.h"
#include "../Test.h"

// the diff of a change to a text
static std::string Diff( const std::string &before, const editHunks_t &hunks ) {
	idEditText text( before );

	text.Replace( hunks );
	return EditDiff_Unified( { "a", "a" }, text.Bytes(), hunks );
}

TEST( diff, unified ) {
	const std::string text = "1\n2\n3\n4\n5\n6\n7\n8\n9\n";

	CHECK_EQ( Diff( text, { { 8, "5", "five" } } ).c_str(),
		"--- a/a\n+++ b/a\n@@ -2,7 +2,7 @@\n 2\n 3\n 4\n-5\n+five\n 6\n 7\n "
	    "8\n" );

	// whole lines come and go without their neighbours
	CHECK_EQ( Diff( text, { { 0, "", "0\n" }, { 16, "9\n", "" } } ).c_str(),
		"--- a/a\n+++ b/a\n@@ -1,3 +1,4 @@\n+0\n 1\n 2\n 3\n"
		"@@ -6,4 +7,3 @@\n 6\n 7\n 8\n-9\n" );

	// lines that stay in a big hunk are no change
	CHECK_EQ( Diff( "a\nb\nc\n", { { 0, "a\nb\nc\n", "a\nB\nc\n" } } ).c_str(),
		"--- a/a\n+++ b/a\n@@ -1,3 +1,3 @@\n a\n-b\n+B\n c\n" );

	CHECK_EQ( Diff( "a", { { 1, "", "b" } } ).c_str(),
		"--- a/a\n+++ b/a\n@@ -1,1 +1,1 @@\n-a\n\\ No newline at end of file\n"
		"+ab\n\\ No newline at end of file\n" );

	CHECK_EQ( Diff( text, {} ).c_str(), "" );
	CHECK_EQ( Diff( text, { { 0, "1", "1" } } ).c_str(), "" );
}

/*
================
Patch

What `patch` does, without looking for a place that fits better: every line of
the diff has to be right. Nothing if one is wrong
================
*/
static std::optional<std::string> Patch(
	const std::string &before, const std::string &diff ) {
	std::istringstream lines( diff );
	std::string        line;
	std::string        out;
	size_t             at = 0;
	int                number = 1;

	const auto takeLine = [&] {
		const size_t end = before.find( '\n', at );
		const size_t next = end == std::string::npos ? before.size() : end + 1;
		std::string  taken = before.substr( at, next - at );

		at = next;
		number++;
		return taken;
	};

	std::getline( lines, line );
	std::getline( lines, line );

	std::string *last = nullptr;
	std::string  expected;
	while ( std::getline( lines, line ) ) {
		if ( line.starts_with( "@@" ) ) {
			int start = 0;
			int count = 0;
			if ( sscanf( line.c_str(), "@@ -%d,%d", &start, &count ) != 2 ) {
				return std::nullopt;
			}
			while ( number < start + ( count == 0 ) ) {
				out += takeLine();
			}
			continue;
		}
		if ( line.starts_with( "\\" ) ) {
			// there was no line end
			if ( last ) {
				last->pop_back();
			}
			continue;
		}

		const bool isRemoved = line[0] == '-';
		const bool isAdded = line[0] == '+';
		line.erase( 0, 1 );
		line += '\n';

		if ( !isAdded ) {
			const std::string taken = takeLine();
			if ( taken != line && taken + "\n" != line ) {
				return std::nullopt;
			}
			line = taken;
		}
		if ( !isRemoved ) {
			out += line;
		}
		last = isAdded ? &out : nullptr;
	}
	return out + before.substr( at );
}

TEST( diff, patches ) {
	std::mt19937 random( 7 );

	const auto lines = [&]( int count ) {
		std::string text;
		for ( int i = 0; i < count; i++ ) {
			text += static_cast<char>( 'a' + random() % 4 );
			text += random() % 3 ? "\n" : "";
		}
		return text;
	};

	for ( int i = 0; i < 20000; i++ ) {
		const std::string before = lines( random() % 60 );
		editHunks_t       hunks;
		size_t            at = 0;

		for ( int j = random() % 5; j > 0; j-- ) {
			at += random() % 30;
			if ( at > before.size() ) {
				break;
			}
			const std::string removed = before.substr( at, random() % 4 );
			hunks.push_back( { at, removed, lines( random() % 4 ) } );
			at += removed.size();
		}

		idEditText after( before );
		after.Replace( hunks );

		const std::string diff =
			EditDiff_Unified( { "a", "a" }, after.Bytes(), hunks );
		const auto patched = Patch( before, diff );
		if ( !patched || *patched != after.Bytes() ) {
			idTest::Fail( __FILE__, __LINE__, diff.c_str() );
			idTest::Fail( __FILE__, __LINE__, diff.c_str() );
			return;
		}
	}
}
