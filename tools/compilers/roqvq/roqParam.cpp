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

#include "../../../idlib/precompiled.h"

#include "roqParam.h"

const int TIMECODE_FPS = 30;

/*
================
roqParam::InitFromFile
================
*/
bool roqParam::InitFromFile( const char *fileName ) {
	idParser src( fileName,
		LEXFL_NOSTRINGCONCAT | LEXFL_NOSTRINGESCAPECHARS
			| LEXFL_ALLOWPATHNAMES );
	idToken  token;

	if ( !src.IsLoaded() ) {
		common->Printf( "Error: can't open param file %s\n", fileName );
		return false;
	}

	common->Printf( "initFromFile: %s\n", fileName );

	while ( src.ReadToken( &token ) ) {
		if ( token.Icmp( "input_dir" ) == 0 ) {
			src.ReadToken( &token );
			currentPath = token;
		} else if ( token.Icmp( "filename" ) == 0 ) {
			src.ReadToken( &token );
			outputFilename = token;
		} else if ( token.Icmp( "input" ) == 0 ) {
			ParseInput( src );
		} else if ( token.Icmp( "fullsearch" ) == 0 ) {
			normalframesize += normalframesize / 2;
		} else if ( token.Icmp( "firstframesize" ) == 0 ) {
			firstframesize = src.ParseInt();
		} else if ( token.Icmp( "normalframesize" ) == 0 ) {
			normalframesize = src.ParseInt();
		} else if ( token.Icmp( "timecode" ) == 0 ) {
			useTimecodeForRange = true;
			firstframesize = 12 * 1024;
			normalframesize = 4500;
		} else if ( token.Icmp( "24_fps_in_30_fps_out" ) == 0 ) {
			twentyFourToThirty = true;
		} else if ( token.Icmp( "sound" ) == 0 ) {
			src.ReadToken( &token );
			hasSound = true;
		} else if ( token.Icmp( "has_sound" ) == 0 ) {
			hasSound = true;
		}
	}

	numInputFiles = 0;
	for ( const inputRange_t &range : input ) {
		numInputFiles += range.numFiles;
	}
	if ( twentyFourToThirty ) {
		numInputFiles += numInputFiles / 4;
	}

	common->Printf( "  + reading a total of %d frames in %s\n", numInputFiles,
		currentPath.c_str() );

	return true;
}

/*
================
roqParam::ParseInput

A line for each image or range of images, up to end_input
================
*/
void roqParam::ParseInput( idParser &src ) {
	idToken token;

	input.Clear();

	while ( src.ReadToken( &token ) ) {
		if ( token.Icmp( "end_input" ) == 0 ) {
			return;
		}

		// names and ranges may come in pieces
		idStr line = token;
		while ( src.ReadTokenOnLine( &token ) ) {
			line += token;
		}

		inputRange_t &range = input.Alloc();
		const int     bracket = line.Find( '[' );

		if ( bracket == -1 ) {
			range.name = line;
			continue;
		}

		range.name = line.Left( bracket );
		if ( range.name.Find( '*' ) == -1 ) {
			common->Error( "Error: %s has no * for its range", line.c_str() );
		}
		ParseRange( line.c_str() + bracket + 1, range );
	}

	common->Error( "Error: no end_input" );
}

/*
================
roqParam::ParseRange

What follows the bracket: `<from>-<to>]` or `<from>-<to>+<by>]`
================
*/
void roqParam::ParseRange( const char *text, inputRange_t &range ) const {
	int       numDigits, dummy;
	const int start = ParseRangeNumber( text, numDigits );

	if ( text[-numDigits] == '0' && numDigits > 1 ) {
		range.padding = numDigits;
	}

	if ( *text++ != '-' ) {
		common->Error( "Error: invalid range on middle" );
	}
	const int end = ParseRangeNumber( text, dummy );

	int step = 1;
	if ( *text == '+' ) {
		text++;
		const char *digits = text;
		step = strtol( digits, const_cast<char **>( &text ), 10 );
	}
	if ( *text != ']' || step <= 0 ) {
		common->Error( "Error: invalid range on close" );
	}

	range.start = start;
	range.step = start <= end ? step : -step;
	range.numFiles = abs( end - start ) / step + 1;
}

/*
================
roqParam::ParseRangeNumber
================
*/
int roqParam::ParseRangeNumber( const char *&text, int &numDigits ) const {
	const char *const first = text;
	const int number = strtol( first, const_cast<char **>( &text ), 10 );

	numDigits = text - first;
	if ( numDigits == 0 ) {
		common->Error( "Error: a range needs numbers" );
	}

	if ( !useTimecodeForRange ) {
		return number;
	}

	const int hours = number / 1000000;
	const int minutes = number / 10000 % 100;
	const int seconds = number / 100 % 100;
	const int frames = number % 100;

	return ( ( hours * 60 + minutes ) * 60 + seconds ) * TIMECODE_FPS + frames;
}

/*
================
roqParam::InputFileName

The path of the image for a frame
================
*/
idStr roqParam::InputFileName( int n ) const {
	assert( n >= 0 && n < numInputFiles );

	// overcome starting at zero by ++ing and then --ing.
	if ( twentyFourToThirty ) {
		n++;
		n = ( n / 5 ) * 4 + ( n % 5 );
		n--;
	}

	int onRange = 0;
	while ( n >= input[onRange].numFiles ) {
		n -= input[onRange].numFiles;
		onRange++;
	}

	const inputRange_t &range = input[onRange];
	idStr               fileName = range.name;
	const int           star = fileName.Find( '*' );

	if ( range.step != 0 ) {
		const int index = range.start + n * range.step;
		idStr     number;

		if ( useTimecodeForRange ) {
			const int seconds = index / TIMECODE_FPS;
			const int hour = seconds / ( 60 * 60 );
			const int minute = seconds / 60 % 60;

			sprintf( number, "%.02d%.02d/%.02d%.02d%.02d%.02d", hour, minute,
				hour, minute, seconds % 60, index % TIMECODE_FPS );
		} else {
			sprintf( number, "%0*d", range.padding, index );
		}

		fileName = range.name.Left( star ) + number
			+ range.name.Right( range.name.Length() - star - 1 );
	}

	if ( currentPath.Length() ) {
		fileName = currentPath + "/" + fileName;
	}
	for ( int i = 0; i < fileName.Length(); i++ ) {
		if ( fileName[i] == '^' ) {
			fileName[i] = ' ';
		}
	}

	return fileName;
}
