// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <random>
#include <span>
#include <system_error>

#include "precompiled.h"

#include "EditText.h"

namespace fs = std::filesystem;

std::string_view idEditText::Get( size_t offset, size_t length ) const {
	return std::string_view( bytes ).substr( offset, length );
}

editPlace_t idEditText::PlaceOf( size_t offset ) const {
	const std::string_view before =
		std::string_view( bytes ).substr( 0, offset );
	const size_t lineStart = before.rfind( '\n' ) + 1; // npos + 1 is 0

	return { static_cast<int>( std::ranges::count( before, '\n' ) ) + 1,
		static_cast<int>( before.size() - lineStart ) + 1 };
}

std::string_view idEditText::LineEnd() const {
	const size_t end = bytes.find( '\n' );

	return end != std::string::npos && end > 0 && bytes[end - 1] == '\r'
		? "\r\n"
		: "\n";
}

std::string idEditText::WithLineEnds( std::string_view lines ) const {
	std::string converted;

	for ( size_t i = 0; i < lines.size(); i++ ) {
		if ( lines[i] == '\n' ) {
			converted += LineEnd();
		} else if ( lines[i] != '\r' || i + 1 == lines.size()
			|| lines[i + 1] != '\n' ) {
			converted += lines[i];
		}
	}
	return converted;
}

bool EditText_IsBlank( std::string_view text ) {
	return text.find_first_not_of( " \t\r" ) == std::string_view::npos;
}

/*
================
EditText_LineStart, EditText_LineEnd

The end is after the \n, if there is one
================
*/
size_t EditText_LineStart( std::string_view text, size_t offset ) {
	return offset == 0 ? 0 : text.rfind( '\n', offset - 1 ) + 1;
}

size_t EditText_LineEnd( std::string_view text, size_t offset ) {
	const size_t end = text.find( '\n', offset );
	return end == std::string_view::npos ? text.size() : end + 1;
}

/*
================
EditText_CheckString

The format has no way to write a quote or a line end in a string
================
*/
editResult_t<void> EditText_CheckString(
	std::string_view string, const char *what ) {
	if ( string.find_first_of( std::string_view( "\"\n\r\0", 4 ) )
		!= std::string_view::npos ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			std::string( what ) + " can't have quotes or line ends in it" );
	}
	return {};
}

/*
==============================================================================

    Changes

==============================================================================
*/

void idEditText::Replace( const editHunks_t &hunks ) {
	if ( hunks.size() == 1 ) {
		const editHunk_t &hunk = hunks.front();

		bytes.replace( hunk.offset, hunk.removed.size(), hunk.inserted );
		return;
	}

	// build it anew, or many hunks would move the end of the text many times
	std::string changed;
	size_t      done = 0;

	changed.reserve( bytes.size() );
	for ( const editHunk_t &hunk : hunks ) {
		assert( hunk.offset >= done );
		assert( Get( hunk.offset, hunk.removed.size() ) == hunk.removed );

		changed.append( bytes, done, hunk.offset - done );
		changed += hunk.inserted;
		done = hunk.End();
	}
	changed.append( bytes, done );
	bytes = std::move( changed );
}

editHunks_t idEditText::Inverse( const editHunks_t &hunks ) {
	editHunks_t inverse;
	size_t      inserted = 0;
	size_t      removed = 0;

	for ( const editHunk_t &hunk : hunks ) {
		inverse.push_back(
			{ hunk.offset + inserted - removed, hunk.inserted, hunk.removed } );
		inserted += hunk.inserted.size();
		removed += hunk.removed.size();
	}
	return inverse;
}

/*
================
CombineGroup

Two changes meet at the text between them: first made it, second starts from
it. Both are given with the offsets and bytes of that text in offset and
removed, so first is the inverse of a change. The hunks cover the range from
begin to end together. Return the range as from makes it: the hunks of from
applied, the rest as it is between the changes, which other knows
================
*/
static std::string CombineGroup( std::span<const editHunk_t> from,
	std::span<const editHunk_t> other, size_t begin, size_t end ) {
	std::string text;

	const auto copyBetween = [&]( size_t copied, size_t stop ) {
		for ( const editHunk_t &hunk : other ) {
			const size_t start = std::max( copied, hunk.offset );
			const size_t last = std::min( stop, hunk.End() );

			if ( start < last ) {
				text.append( hunk.removed, start - hunk.offset, last - start );
			}
		}
	};

	size_t done = begin;
	for ( const editHunk_t &hunk : from ) {
		copyBetween( done, hunk.offset );
		text += hunk.inserted;
		done = hunk.End();
	}
	copyBetween( done, end );
	return text;
}

editHunks_t idEditText::Combine(
	const editHunks_t &first, const editHunks_t &second ) {
	// both with the offsets of the text between them
	const editHunks_t back = Inverse( first );

	editHunks_t combined;
	size_t      i = 0;
	size_t      j = 0;
	size_t      inserted = 0; // by the hunks of first that are done
	size_t      removed = 0;

	while ( i < back.size() || j < second.size() ) {
		const size_t firstBack = i;
		const size_t firstSecond = j;

		// a group of hunks that touch
		const size_t begin =
			std::min( i < back.size() ? back[i].offset : SIZE_MAX,
				j < second.size() ? second[j].offset : SIZE_MAX );
		size_t end = begin;

		while ( true ) {
			if ( i < back.size() && back[i].offset <= end ) {
				end = std::max( end, back[i++].End() );
			} else if ( j < second.size() && second[j].offset <= end ) {
				end = std::max( end, second[j++].End() );
			} else {
				break;
			}
		}

		const std::span backGroup( back.data() + firstBack, i - firstBack );
		const std::span secondGroup(
			second.data() + firstSecond, j - firstSecond );

		editHunk_t hunk = { begin + removed - inserted,
			CombineGroup( backGroup, secondGroup, begin, end ),
			CombineGroup( secondGroup, backGroup, begin, end ) };

		for ( const editHunk_t &done : backGroup ) {
			inserted += done.removed.size();
			removed += done.inserted.size();
		}
		if ( hunk.removed != hunk.inserted ) {
			combined.push_back( std::move( hunk ) );
		}
	}
	return combined;
}

/*
==============================================================================

    Files

==============================================================================
*/

/*
================
EditText_Hash

FNV-1a on words of 8 bytes, for texts of megabytes. The shift takes what a
product has in its high bits back to the low ones
================
*/
uint64_t EditText_Hash( std::string_view text ) {
	constexpr uint64_t PRIME = 0x100000001b3;

	uint64_t   hash = 0xcbf29ce484222325;
	const auto add = [&]( std::string_view part ) {
		uint64_t word = 0;
		memcpy( &word, part.data(), part.size() );
		hash = ( hash ^ word ) * PRIME;
		hash ^= hash >> 32;
	};
	for ( size_t at = 0; at < text.size(); at += sizeof( uint64_t ) ) {
		add( text.substr( at, sizeof( uint64_t ) ) );
	}
	return hash;
}

idEditText::stamp_t idEditText::StampOf( const std::string &bytes ) {
	return { bytes.size(), EditText_Hash( bytes ) };
}

/*
================
ReadBytes
================
*/
static editResult_t<std::string> ReadBytes( const std::string &path ) {
	std::error_code error;

	if ( !fs::exists( path, error ) ) {
		return EditFail( EDIT_NOT_FOUND, "there is no such file", path );
	}

	// opening a folder works on Linux
	FILE *file = fs::is_regular_file( path, error )
		? fopen( path.c_str(), "rb" )
		: nullptr;
	if ( !file ) {
		return EditFail( EDIT_FILE_ERROR, "the file can't be read", path );
	}

	std::string bytes;
	const auto  size = fs::file_size( path, error );
	if ( !error ) {
		bytes.reserve( size );
	}

	char   buffer[1 << 16];
	size_t length;
	while ( ( length = fread( buffer, 1, sizeof( buffer ), file ) ) > 0 ) {
		bytes.append( buffer, length );
	}
	const bool failed = ferror( file );
	fclose( file );

	if ( failed ) {
		return EditFail( EDIT_FILE_ERROR, "the file can't be read", path );
	}
	return bytes;
}

editResult_t<idEditText> idEditText::Load( const std::string &path ) {
	editResult_t<std::string> bytes = ReadBytes( path );
	if ( !bytes ) {
		return std::unexpected( std::move( bytes.error() ) );
	}

	idEditText text( std::move( *bytes ) );
	text.path = path;
	text.onDisk = StampOf( text.bytes );
	return text;
}

bool idEditText::IsModified() const {
	return onDisk != StampOf( bytes );
}

bool idEditText::IsStale() const {
	const editResult_t<std::string> now = ReadBytes( path );

	return !now || onDisk != StampOf( *now );
}

editResult_t<std::string> idEditText::Rebase( const std::string &file ) {
	return ReadBytes( file ).transform( [&]( std::string now ) {
		path = file;
		onDisk = StampOf( now );
		return now;
	} );
}

std::string idEditText::DiskStamp() const {
	return onDisk
		? std::to_string( onDisk->size ) + "-" + std::to_string( onDisk->hash )
		: std::string();
}

/*
================
idEditText::Write

A whole new file takes the place of the old one: a reader sees the one or the
other, and a full disk costs nothing
================
*/
editResult_t<void> idEditText::Write( const std::string &file ) {
	std::error_code error;

	// a link stays a link, what it points to is written
	fs::path target = fs::weakly_canonical( file, error );
	if ( error ) {
		target = file;
	}

	fs::path temporary = target;
	temporary += "." + std::to_string( std::random_device()() ) + ".tmp";

	FILE *out = fopen( temporary.string().c_str(), "wbx" );
	if ( !out ) {
		return EditFail( EDIT_FILE_ERROR, "the folder can't be written", file );
	}

	const bool written =
		fwrite( bytes.data(), 1, bytes.size(), out ) == bytes.size();
	const bool closed = fclose( out ) == 0;

	if ( written && closed ) {
		const fs::file_status old = fs::status( target, error );
		if ( fs::exists( old ) ) {
			fs::permissions( temporary, old.permissions(), error );
		}
		fs::rename( temporary, target, error );
	}
	if ( !written || !closed || error ) {
		std::error_code ignored;
		fs::remove( temporary, ignored );
		return EditFail( EDIT_FILE_ERROR, "the file can't be written", file );
	}

	path = file;
	onDisk = StampOf( bytes );
	return {};
}

editResult_t<void> idEditText::Save() {
	if ( path.empty() ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "the document has no file yet" );
	}

	const editResult_t<std::string> now = ReadBytes( path );
	if ( !now && now.error().code != EDIT_NOT_FOUND ) {
		return std::unexpected( now.error() );
	}
	if ( !now || StampOf( *now ) != onDisk ) {
		return EditFail( EDIT_CHANGED_ON_DISK,
			now ? "the file has changed since it was read"
				: "the file has been removed since it was read",
			path );
	}
	return Write( path );
}

editResult_t<void> idEditText::SaveAs(
	const std::string &file, bool overwrite ) {
	std::error_code error;

	if ( !overwrite && fs::exists( file, error ) ) {
		return EditFail(
			EDIT_ALREADY_EXISTS, "there is such a file already", file );
	}
	return Write( file );
}
