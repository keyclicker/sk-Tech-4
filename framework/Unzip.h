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

#pragma once

#include <memory>
#include <optional>
#include <vector>

/*
==============================================================================

    Zip files

    A pk4 is a zip. These two read what the engine needs of the format:
    stored and deflated files in one volume, without encryption and zip64.
    Whatever a damaged file says about itself, reading it stays in bounds.

==============================================================================
*/

// a file in the zip, as the directory at the end of the zip describes it
struct zipEntry_t {
	idStr        name;
	unsigned int method;
	unsigned int crc;
	unsigned int compressedSize;
	unsigned int size;
	int64_t      headerPos; // where its own header is
};

// Read the list of files, in the order of the zip. Nothing if it is no zip
std::optional<std::vector<zipEntry_t>> ReadZipDirectory( const char *path );

// Reads one file of a zip, from the beginning to the end
class idZipStream {
public:
	// null if the file is damaged or packed in a way we don't know
	static std::unique_ptr<idZipStream> Open(
		const char *path, const zipEntry_t &entry );

	~idZipStream();

	idZipStream( const idZipStream & ) = delete;
	idZipStream &operator=( const idZipStream & ) = delete;

	// returns less than len only at the end, or where the file is damaged
	int Read( void *buffer, int len );

	void Rewind();

	// how much was read
	int Tell() const;

private:
	struct state_t;

	explicit idZipStream( std::unique_ptr<state_t> state );

	std::unique_ptr<state_t> state;
};
