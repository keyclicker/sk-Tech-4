// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "EditResult.h"

/*
==============================================================================

    Text of a document

    A file as the bytes it has. The only change is to replace a range, and
    everything else keeps its bytes: comments, spaces, the spelling of
    numbers, line ends.

==============================================================================
*/

// A range of the text that is replaced. A change is a list of them: they go
// up, don't overlap, and all offsets are those of the text before the change
struct editHunk_t {
	size_t      offset;
	std::string removed;
	std::string inserted;

	size_t End() const { return offset + removed.size(); }
};

using editHunks_t = std::vector<editHunk_t>;

// Lines and columns start at 1, a tab is one column
struct editPlace_t {
	int line;
	int column;
};

class idEditText {
public:
	idEditText() = default;
	explicit idEditText( std::string bytes ) : bytes( std::move( bytes ) ) {}

	const std::string &Bytes() const { return bytes; }
	std::string_view Get( size_t offset, size_t length ) const;

	editPlace_t PlaceOf( size_t offset ) const;
	// "\r\n" if the first line ends so
	std::string_view LineEnd() const;
	// lines from elsewhere with line ends like those of this text
	std::string WithLineEnds( std::string_view lines ) const;

	void Replace( const editHunks_t &hunks );

	// the change that takes this one back
	static editHunks_t Inverse( const editHunks_t &hunks );
	// One change for two, second comes after first. What it makes grows with
	// the text that changed, not with the number of changes
	static editHunks_t Combine(
		const editHunks_t &first, const editHunks_t &second );

	static editResult_t<idEditText> Load( const std::string &path );

	// Write to where it was loaded from or saved to. Fails with
	// EDIT_CHANGED_ON_DISK if somebody else wrote there in the meantime
	editResult_t<void> Save();
	// Write to another file, which must not exist unless overwrite is set
	editResult_t<void> SaveAs( const std::string &path, bool overwrite );

	// Look at a file as if it had been read now, and change no bytes: it may
	// be overwritten from here on. Returns what is in it
	editResult_t<std::string> Rebase( const std::string &file );

	const std::string &Path() const { return path; }
	// Of the file as it was read or written last, empty without one. Another
	// text has another one
	std::string DiskStamp() const;
	// The bytes are not those on disk. Undo can make it false again
	bool IsModified() const;
	// The file on disk is not the one that was read or written last
	bool IsStale() const;

private:
	// What a file had in it. Contents, not times: a clock is too coarse for
	// two writes in a row, and a touched file is no conflict
	struct stamp_t {
		size_t   size;
		uint64_t hash;

		bool operator==( const stamp_t & ) const = default;
	};

	std::string            bytes;
	std::string            path;
	std::optional<stamp_t> onDisk; // when it was read or written last

	static stamp_t StampOf( const std::string &bytes );
	editResult_t<void> Write( const std::string &file );
};

// The same on every machine, so that a file can keep it
uint64_t EditText_Hash( std::string_view text );

// Where the line of an offset begins, and where the next one does
size_t EditText_LineStart( std::string_view text, size_t offset );
size_t EditText_LineEnd( std::string_view text, size_t offset );
bool EditText_IsBlank( std::string_view text );

// Neither a map nor a decl can have quotes or line ends in a string. The error
// begins with what the string is, "a key"
editResult_t<void> EditText_CheckString(
	std::string_view string, const char *what );
