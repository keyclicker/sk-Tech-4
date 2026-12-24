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

/*
==============================================================================

    The parameter file of the roq command

    input_dir <dir>             the images are there
    filename <file>             the roq file
    input
    <image>                     an image, or many with numbers instead of `*`,
    <image*> [<from>-<to>+<by>]  as long as <from> if that starts with a zero
    end_input

    fullsearch                  frames take half as much again
    firstframesize <bytes>
    normalframesize <bytes>
    sound, has_sound            leave room for a sound track
    timecode                    ranges are hhmmssff at 30 frames a second
    24_fps_in_30_fps_out        every fourth image twice

    `^` in the name of an image is a space. Everything else is passed over,
    old files have more in them.

==============================================================================
*/

class roqParam {
public:
	bool InitFromFile( const char *fileName );

	const char *RoqFilename() const { return outputFilename; }
	int NumberOfFrames() const { return numInputFiles; }
	idStr InputFileName( int n ) const;

	bool HasSound() const { return hasSound; }
	int FirstFrameSize() const { return firstframesize; }
	int NormalFrameSize() const { return normalframesize; }

private:
	struct inputRange_t {
		idStr name; // with a `*` for the number, if there are more than one
		int   numFiles = 1;
		int   start = 0;
		int   step = 0;    // negative for a range that counts down
		int   padding = 0; // digits, 0 for as many as it takes
	};

	void ParseInput( idParser &src );
	void ParseRange( const char *text, inputRange_t &range ) const;
	int ParseRangeNumber( const char *&text, int &numDigits ) const;

	idStr outputFilename;
	idStr currentPath;
	int   numInputFiles = 0;
	int   firstframesize = 56 * 1024;
	int   normalframesize = 20000;
	bool  useTimecodeForRange = false;
	bool  twentyFourToThirty = false;
	bool  hasSound = false;

	idList<inputRange_t> input;
};
