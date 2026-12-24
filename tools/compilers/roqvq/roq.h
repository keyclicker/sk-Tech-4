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

#include "quaddefs.h"
#include "roqParam.h"

class codec;

// four bytes for each pixel
class NSBitmapImageRep {
public:
	NSBitmapImageRep( const char *filename );
	NSBitmapImageRep( int wide, int high );

	int pixelsWide() const { return width; }
	int pixelsHigh() const { return height; }
	const byte *Pixel( int x, int y ) const;
	byte *Pixel( int x, int y );

private:
	idList<byte> bitmap;
	int          width;
	int          height;
};

/*
==============================================================================

    roq

    Writes a .roq file, the video format of the game. What is in a frame is
    up to the codec.

==============================================================================
*/

class roq {
public:
	roq();
	~roq();

	void EncodeStream( const char *paramInputFile );

	const roqParam &Param() const { return param; }

	// codebook is as it is in the file, FILE_CODEBOOK_SIZE bytes
	void WriteFrame(
		const quadcel *pquad, int numQuadCels, const byte *codebook );

private:
	void InitRoQFile( const NSBitmapImageRep &image );
	void WriteChunk( word id, const byte *data, int size, word flags );
	void WriteHangFrame();

	roqParam               param;
	std::unique_ptr<codec> encoder;
	idFile                *RoQFile = nullptr;
	bool                   firstFrame = true;
};
