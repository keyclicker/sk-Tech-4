/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"

#include "Unzip.h"

#include <algorithm>
#include <climits>
#include <array>
#include <string>

#include <miniz.h>

/*
==============================================================================

    Reading fields of the format

    https://pkware.cachefly.net/webdocs/casestudies/APPNOTE.TXT

==============================================================================
*/

struct fileCloser_t {
	void operator()( FILE *file ) const { fclose( file ); }
};

using filePtr_t = std::unique_ptr<FILE, fileCloser_t>;

static constexpr unsigned int LOCAL_HEADER_MAGIC = 0x04034b50;
static constexpr unsigned int DIRECTORY_MAGIC = 0x02014b50;
static constexpr unsigned int DIRECTORY_END_MAGIC = 0x06054b50;

static constexpr int LOCAL_HEADER_SIZE = 30;
static constexpr int DIRECTORY_ENTRY_SIZE = 46;
static constexpr int DIRECTORY_END_SIZE = 22;
static constexpr int MAX_COMMENT_SIZE = 0xffff;

static constexpr unsigned int METHOD_STORED = 0;
static constexpr unsigned int METHOD_DEFLATED = 8;

// the header does not know size and checksum yet, they follow the data
static constexpr unsigned int FLAG_SIZE_FOLLOWS = 1 << 3;

static unsigned int ReadWord( const byte *data ) {
	return data[0] | data[1] << 8;
}

static unsigned int ReadLong( const byte *data ) {
	return ReadWord( data ) | ReadWord( data + 2 ) << 16;
}

/*
================
ReadAt
================
*/
static bool ReadAt( FILE *file, int64_t pos, void *buffer, size_t size ) {
	return fseeko( file, pos, SEEK_SET ) == 0
		&& fread( buffer, 1, size, file ) == size;
}

/*
==============================================================================

    The directory

==============================================================================
*/

struct directoryEnd_t {
	int          numEntries;
	unsigned int size;
	int64_t      pos;
	int64_t      zipPos; // where the zip begins, after a program for example
};

/*
================
FindDirectory

The record at the very end says where the directory is. Only a comment of
unknown length is behind it
================
*/
static std::optional<directoryEnd_t> FindDirectory( FILE *file ) {
	if ( fseeko( file, 0, SEEK_END ) != 0 ) {
		return std::nullopt;
	}

	const int64_t length = ftello( file );
	const int     tailSize = static_cast<int>(
        std::min<int64_t>( length, DIRECTORY_END_SIZE + MAX_COMMENT_SIZE ) );

	std::vector<byte> tail( std::max( tailSize, 0 ) );
	if ( !ReadAt( file, length - tailSize, tail.data(), tail.size() ) ) {
		return std::nullopt;
	}

	for ( int i = tailSize - DIRECTORY_END_SIZE; i >= 0; i-- ) {
		const byte *record = tail.data() + i;

		if ( ReadLong( record ) != DIRECTORY_END_MAGIC ) {
			continue;
		}

		const unsigned int disk = ReadWord( record + 4 );
		const unsigned int directoryDisk = ReadWord( record + 6 );
		const unsigned int numEntriesOnDisk = ReadWord( record + 8 );
		const unsigned int numEntries = ReadWord( record + 10 );
		const unsigned int size = ReadLong( record + 12 );
		const unsigned int offset = ReadLong( record + 16 );

		const int64_t pos = length - tailSize + i - size;
		if ( disk != 0 || directoryDisk != 0 || numEntries != numEntriesOnDisk
			|| pos < offset ) {
			return std::nullopt;
		}

		return directoryEnd_t{ static_cast<int>( numEntries ), size, pos,
			pos - offset };
	}
	return std::nullopt;
}

/*
================
ReadZipDirectory
================
*/
std::optional<std::vector<zipEntry_t>> ReadZipDirectory( const char *path ) {
	const filePtr_t file( fopen( path, "rb" ) );
	if ( !file ) {
		return std::nullopt;
	}

	const std::optional<directoryEnd_t> end = FindDirectory( file.get() );
	if ( !end ) {
		return std::nullopt;
	}

	std::vector<byte> directory( end->size );
	if ( !ReadAt( file.get(), end->pos, directory.data(), directory.size() ) ) {
		return std::nullopt;
	}

	std::vector<zipEntry_t> entries;
	entries.reserve( end->numEntries );

	size_t pos = 0;
	for ( int i = 0; i < end->numEntries; i++ ) {
		const byte *record = directory.data() + pos;

		if ( directory.size() - pos < DIRECTORY_ENTRY_SIZE
			|| ReadLong( record ) != DIRECTORY_MAGIC ) {
			common->Warning( "%s: the directory ends after %d of %d files",
				path, i, end->numEntries );
			break;
		}

		const unsigned int nameLength = ReadWord( record + 28 );
		const unsigned int extraLength = ReadWord( record + 30 );
		const unsigned int commentLength = ReadWord( record + 32 );

		pos += DIRECTORY_ENTRY_SIZE;
		if ( directory.size() - pos
			< nameLength + extraLength + commentLength ) {
			common->Warning( "%s: file %d is not whole", path, i );
			break;
		}

		const std::string name(
			reinterpret_cast<const char *>( directory.data() + pos ),
			nameLength );
		pos += nameLength + extraLength + commentLength;

		zipEntry_t &entry = entries.emplace_back();
		entry.name = name.c_str();
		entry.method = ReadWord( record + 10 );
		entry.crc = ReadLong( record + 16 );
		entry.compressedSize = ReadLong( record + 20 );
		entry.size = ReadLong( record + 24 );
		entry.headerPos = end->zipPos + ReadLong( record + 42 );
	}
	return entries;
}

/*
==============================================================================

    idZipStream

==============================================================================
*/

struct idZipStream::state_t {
	~state_t() { EndInflate(); }

	void BeginInflate();
	void EndInflate();

	// have something in the input, false at its end
	bool FillInput();

	int ReadStored( byte *buffer, int len );
	int ReadDeflated( byte *buffer, int len );

	filePtr_t file;
	idStr     path;

	zipEntry_t entry;
	int64_t    dataPos; // where the packed data begins

	unsigned int numPacked;   // bytes taken from the file
	unsigned int numUnpacked; // bytes given to the caller
	unsigned int crc;         // of those

	z_stream stream;
	bool     inflating = false; // the stream has memory of its own
	bool     damaged;

	std::array<byte, 65536> input;
};

/*
================
idZipStream::state_t::BeginInflate
================
*/
void idZipStream::state_t::BeginInflate() {
	EndInflate();

	// a negative window: the data has no header of zlib
	stream = {};
	inflating = inflateInit2( &stream, -MZ_DEFAULT_WINDOW_BITS ) == Z_OK;
	damaged = !inflating;
}

/*
================
idZipStream::state_t::EndInflate
================
*/
void idZipStream::state_t::EndInflate() {
	if ( inflating ) {
		inflateEnd( &stream );
		inflating = false;
	}
}

/*
================
idZipStream::state_t::FillInput
================
*/
bool idZipStream::state_t::FillInput() {
	if ( stream.avail_in > 0 ) {
		return true;
	}

	const size_t size =
		std::min<size_t>( input.size(), entry.compressedSize - numPacked );
	if ( size == 0
		|| !ReadAt( file.get(), dataPos + numPacked, input.data(), size ) ) {
		return false;
	}

	numPacked += size;
	stream.next_in = input.data();
	stream.avail_in = size;
	return true;
}

/*
================
idZipStream::state_t::ReadStored
================
*/
int idZipStream::state_t::ReadStored( byte *buffer, int len ) {
	int count = 0;

	while ( count < len && FillInput() ) {
		const int size =
			std::min( len - count, static_cast<int>( stream.avail_in ) );

		memcpy( buffer + count, stream.next_in, size );
		stream.next_in += size;
		stream.avail_in -= size;
		count += size;
	}
	return count;
}

/*
================
idZipStream::state_t::ReadDeflated
================
*/
int idZipStream::state_t::ReadDeflated( byte *buffer, int len ) {
	stream.next_out = buffer;
	stream.avail_out = len;

	while ( stream.avail_out > 0 ) {
		// the end of the input may still have output in the window
		FillInput();

		const unsigned int left = stream.avail_out + stream.avail_in;
		const int          result = inflate( &stream, Z_SYNC_FLUSH );

		if ( result != Z_OK || stream.avail_out + stream.avail_in == left ) {
			break;
		}
	}
	return len - stream.avail_out;
}

/*
================
idZipStream::idZipStream
================
*/
idZipStream::idZipStream( std::unique_ptr<state_t> state )
	: state( std::move( state ) ) {}

/*
================
idZipStream::~idZipStream
================
*/
idZipStream::~idZipStream() = default;

/*
================
idZipStream::Open
================
*/
std::unique_ptr<idZipStream> idZipStream::Open(
	const char *path, const zipEntry_t &entry ) {
	if ( entry.method != METHOD_STORED && entry.method != METHOD_DEFLATED ) {
		common->Warning(
			"%s in %s is packed in an unknown way", entry.name.c_str(), path );
		return nullptr;
	}
	if ( entry.size > INT_MAX ) {
		common->Warning( "%s in %s is too big", entry.name.c_str(), path );
		return nullptr;
	}

	auto state = std::make_unique_for_overwrite<state_t>();
	byte header[LOCAL_HEADER_SIZE];

	state->file.reset( fopen( path, "rb" ) );
	if ( !state->file
		|| !ReadAt(
			state->file.get(), entry.headerPos, header, sizeof( header ) ) ) {
		common->Warning( "%s in %s can't be read", entry.name.c_str(), path );
		return nullptr;
	}

	// the header repeats the directory, a zip where they differ is damaged
	const bool sizeFollows = ReadWord( header + 6 ) & FLAG_SIZE_FOLLOWS;
	if ( ReadLong( header ) != LOCAL_HEADER_MAGIC
		|| ReadWord( header + 8 ) != entry.method
		|| ( !sizeFollows
			&& ( ReadLong( header + 14 ) != entry.crc
				|| ReadLong( header + 18 ) != entry.compressedSize
				|| ReadLong( header + 22 ) != entry.size ) ) ) {
		common->Warning( "%s in %s is damaged", entry.name.c_str(), path );
		return nullptr;
	}

	state->path = path;
	state->entry = entry;
	state->dataPos = entry.headerPos + LOCAL_HEADER_SIZE
		+ ReadWord( header + 26 ) + ReadWord( header + 28 );

	std::unique_ptr<idZipStream> stream(
		new idZipStream( std::move( state ) ) );
	stream->Rewind();
	return stream;
}

/*
================
idZipStream::Rewind
================
*/
void idZipStream::Rewind() {
	state->numPacked = 0;
	state->numUnpacked = 0;
	state->crc = 0;
	state->damaged = false;

	if ( state->entry.method == METHOD_DEFLATED ) {
		state->BeginInflate();
	} else {
		state->stream = {};
	}
}

/*
================
idZipStream::Read
================
*/
int idZipStream::Read( void *buffer, int len ) {
	len = std::min(
		len, static_cast<int>( state->entry.size - state->numUnpacked ) );
	if ( len <= 0 || state->damaged ) {
		return 0;
	}

	byte     *data = static_cast<byte *>( buffer );
	const int count = state->entry.method == METHOD_DEFLATED
		? state->ReadDeflated( data, len )
		: state->ReadStored( data, len );

	state->crc = crc32( state->crc, data, count );
	state->numUnpacked += count;

	// say it once, what was read is all there is
	const bool atEnd = state->numUnpacked == state->entry.size;
	if ( count < len || ( atEnd && state->crc != state->entry.crc ) ) {
		state->damaged = true;
		common->Warning( "%s in %s is damaged", state->entry.name.c_str(),
			state->path.c_str() );
	}
	return count;
}

/*
================
idZipStream::Tell
================
*/
int idZipStream::Tell() const {
	return state->numUnpacked;
}
