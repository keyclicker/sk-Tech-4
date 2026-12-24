// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditDiff.h"

static constexpr int CONTEXT_LINES = 3;

// more lines than this times this are not compared, all of them are replaced
static constexpr size_t MAX_COMPARED = 4 << 20;

using diffLines_t = std::vector<std::string_view>;

/*
================
SplitLines

Each with its end, the last one may have none
================
*/
static diffLines_t SplitLines( std::string_view text ) {
	diffLines_t lines;

	while ( !text.empty() ) {
		const size_t end = text.find( '\n' );
		const size_t length =
			end == std::string_view::npos ? text.size() : end + 1;

		lines.push_back( text.substr( 0, length ) );
		text.remove_prefix( length );
	}
	return lines;
}

/*
==============================================================================

    idDiffWriter

    Gets the lines of both texts from the first to the last, and writes those
    that are close to a change

==============================================================================
*/

class idDiffWriter {
public:
	// this one is kept, so it has to be of the text that stays
	void Same( std::string_view line );
	void Removed( std::string_view line ) { Changed( '-', line ); }
	void Added( std::string_view line ) { Changed( '+', line ); }

	// same lines that are too far from any change to be shown
	void Skip( int numLines );

	std::string Finish() {
		EndBlock();
		return std::move( out );
	}

private:
	std::string out;
	int         oldLine = 1;
	int         newLine = 1;
	diffLines_t before; // same lines that a change may need

	// the block at hand
	std::string block;
	int         oldStart = 0;
	int         newStart = 0;
	int         numOld = 0;
	int         numNew = 0;
	diffLines_t after; // same lines since the last change in it

	void Changed( char sign, std::string_view line );
	void Append( char sign, std::string_view line );
	void EndBlock();
};

void idDiffWriter::Append( char sign, std::string_view line ) {
	block += sign;
	block += line;
	if ( !line.ends_with( '\n' ) ) {
		block += "\n\\ No newline at end of file\n";
	}

	numOld += sign != '+';
	numNew += sign != '-';
}

void idDiffWriter::Same( std::string_view line ) {
	oldLine++;
	newLine++;

	if ( !block.empty() ) {
		after.push_back( line );
		if ( after.size() > 2 * CONTEXT_LINES ) {
			EndBlock();
		}
		return;
	}

	before.push_back( line );
	if ( before.size() > CONTEXT_LINES ) {
		before.erase( before.begin() );
	}
}

void idDiffWriter::Skip( int numLines ) {
	EndBlock();
	before.clear();
	oldLine += numLines;
	newLine += numLines;
}

void idDiffWriter::Changed( char sign, std::string_view line ) {
	if ( block.empty() ) {
		oldStart = oldLine - static_cast<int>( before.size() );
		newStart = newLine - static_cast<int>( before.size() );
		after = std::exchange( before, {} );
	}
	for ( const std::string_view same : std::exchange( after, {} ) ) {
		Append( ' ', same );
	}

	Append( sign, line );
	oldLine += sign == '-';
	newLine += sign == '+';
}

/*
================
idDiffWriter::EndBlock

Lines after the last change beyond the context belong to the next block
================
*/
void idDiffWriter::EndBlock() {
	if ( block.empty() ) {
		return;
	}

	const size_t shown = std::min<size_t>( after.size(), CONTEXT_LINES );
	for ( size_t i = 0; i < shown; i++ ) {
		Append( ' ', after[i] );
	}

	const size_t rest = std::min<size_t>( after.size() - shown, CONTEXT_LINES );
	before.assign( after.end() - static_cast<ptrdiff_t>( rest ), after.end() );
	after.clear();

	// a range without lines starts at the line before it
	const auto range = []( int start, int count ) {
		return std::to_string( count ? start : start - 1 ) + ","
			+ std::to_string( count );
	};
	out += "@@ -" + range( oldStart, numOld ) + " +" + range( newStart, numNew )
		+ " @@\n" + block;

	block.clear();
	numOld = 0;
	numNew = 0;
}

/*
================
CompareLines

The longest common subsequence stays, all else is removed or added
================
*/
static void CompareLines(
	const diffLines_t &before, const diffLines_t &after, idDiffWriter &out ) {
	const size_t numBefore = before.size();
	const size_t numAfter = after.size();
	const bool   isCompared = numBefore * numAfter <= MAX_COMPARED;
	const size_t stride = numAfter + 1;

	// how many lines can stay from here to the end
	std::vector<int> common( isCompared ? ( numBefore + 1 ) * stride : 0 );
	if ( isCompared ) {
		for ( size_t i = numBefore; i-- > 0; ) {
			for ( size_t j = numAfter; j-- > 0; ) {
				common[i * stride + j] = before[i] == after[j]
					? common[( i + 1 ) * stride + j + 1] + 1
					: std::max( common[( i + 1 ) * stride + j],
						  common[i * stride + j + 1] );
			}
		}
	}

	size_t i = 0;
	size_t j = 0;
	while ( i < numBefore && j < numAfter && isCompared ) {
		if ( before[i] == after[j] ) {
			out.Same( after[j] );
			i++;
			j++;
		} else if ( common[( i + 1 ) * stride + j]
			>= common[i * stride + j + 1] ) {
			out.Removed( before[i++] );
		} else {
			out.Added( after[j++] );
		}
	}
	for ( ; i < numBefore; i++ ) {
		out.Removed( before[i] );
	}
	for ( ; j < numAfter; j++ ) {
		out.Added( after[j] );
	}
}

/*
================
WriteSame

Lines that no hunk touches. The middle of many is only counted
================
*/
static void WriteSame( std::string_view text, idDiffWriter &out ) {
	constexpr size_t kept = 2 * CONTEXT_LINES + 1;

	size_t head = 0;
	for ( size_t i = 0; i < kept && head < text.size(); i++ ) {
		head = std::min( text.find( '\n', head ), text.size() - 1 ) + 1;
	}

	size_t tail = text.size();
	for ( size_t i = 0; i < kept && tail > head; i++ ) {
		// the end of the line before the last one, which has an end of its own
		const size_t end =
			tail > 1 ? text.rfind( '\n', tail - 2 ) : std::string_view::npos;
		tail = end == std::string_view::npos ? 0 : end + 1;
	}
	tail = std::max( tail, head );

	for ( const std::string_view line : SplitLines( text.substr( 0, head ) ) ) {
		out.Same( line );
	}
	if ( tail > head ) {
		out.Skip( static_cast<int>(
			std::ranges::count( text.substr( head, tail - head ), '\n' ) ) );
	}
	for ( const std::string_view line : SplitLines( text.substr( tail ) ) ) {
		out.Same( line );
	}
}

/*
================
EditDiff_Unified
================
*/
std::string EditDiff_Unified( const editDiffNames_t &names,
	std::string_view after, const editHunks_t &hunks ) {
	// what a hunk has inserted, as a range of the new text
	const editHunks_t inverse = idEditText::Inverse( hunks );

	const auto isLineStart = [&]( size_t offset ) {
		return offset == 0 || after[offset - 1] == '\n';
	};

	idDiffWriter out;
	size_t       done = 0;

	for ( size_t i = 0; i < inverse.size(); ) {
		// whole lines, for all the hunks that share them
		const size_t first = inverse[i].offset;
		const size_t begin = first ? after.rfind( '\n', first - 1 ) + 1 : 0;
		size_t       end = begin;
		std::string  before;

		do {
			const editHunk_t &hunk = inverse[i++];

			// the line that the last hunk has finished goes on here
			if ( hunk.offset < end ) {
				before.resize( before.size() - ( end - hunk.offset ) );
			} else {
				before += after.substr( end, hunk.offset - end );
			}
			before += hunk.inserted;
			end = hunk.End();

			// the rest of the line, unless both texts have a line end here
			const bool isWhole = isLineStart( end )
				&& ( before.empty() || before.ends_with( '\n' ) );
			if ( !isWhole ) {
				const size_t lineEnd = after.find( '\n', end );
				const size_t rest = lineEnd == std::string_view::npos
					? after.size()
					: lineEnd + 1;
				before += after.substr( end, rest - end );
				end = rest;
			}
		} while ( i < inverse.size()
			&& ( inverse[i].offset < end || !isLineStart( end ) ) );

		WriteSame( after.substr( done, begin - done ), out );
		CompareLines( SplitLines( before ),
			SplitLines( after.substr( begin, end - begin ) ), out );
		done = end;
	}
	if ( done < after.size() ) {
		WriteSame( after.substr( done ), out );
	}

	const std::string changes = out.Finish();
	if ( changes.empty() ) {
		return "";
	}
	return "--- " + ( names.before.empty() ? "/dev/null" : "a/" + names.before )
		+ "\n+++ b/" + names.after + "\n" + changes;
}
