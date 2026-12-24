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

#ifndef __BYTEREADER_H__
#define __BYTEREADER_H__

#include <span>

/*
===============================================================================

    Reads the little endian numbers of a file in memory.

    After the end of the file it reads zeros, so a damaged file can't lead
    out of it. IsCutOff tells whether that happened.

===============================================================================
*/

class idByteReader {
public:
	explicit idByteReader( std::span<const byte> data ) : left( data ) {}

	int Byte() {
		if ( left.empty() ) {
			cutOff = true;
			return 0;
		}

		const int value = left.front();
		left = left.subspan( 1 );
		return value;
	}

	int Word() {
		const int low = Byte();
		return low | Byte() << 8;
	}

	int Long() {
		const unsigned int low = Word();
		return static_cast<int>(
			low | static_cast<unsigned int>( Word() ) << 16 );
	}

	void Skip( size_t count ) {
		if ( count > left.size() ) {
			cutOff = true;
			count = left.size();
		}
		left = left.subspan( count );
	}

	std::span<const byte> Left() const { return left; }
	bool IsCutOff() const { return cutOff; }

private:
	std::span<const byte> left;
	bool                  cutOff = false;
};

#endif /* !__BYTEREADER_H__ */
