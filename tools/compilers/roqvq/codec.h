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
#include "roq.h"

/*
==============================================================================

    codec

    Finds for every quad of a frame the way that costs least and looks best,
    within the size a frame may have. Remembers the last two frames like the
    player does, which draws into them by turns: a quad that didn't move is
    what it was two frames ago, a copied one comes from the last frame.

==============================================================================
*/

class codec {
public:
	codec( roq &file );

	void SparseEncode( const NSBitmapImageRep &frame );

private:
	void InitImages( const NSBitmapImageRep &frame );
	void QuadX( int startX, int startY, int quadSize );
	void MakePreviousImage();

	// the codebooks
	void Segment();
	void VQ( int numEntries, int dimension, const byte *vectors, float *snr,
		double *codebook, bool optimize );
	int BestCodeword(
		const byte *vector, int dimension, const double *codebook ) const;

	// encode a cel one way each, and note the error
	void FvqData( const byte *cel, quadcel *pquad ) const;
	void VqData8( const byte *cel, quadcel *pquad ) const;
	void VqData4( const byte *cel, quadcel *pquad ) const;
	void VqData2( const byte *cel, quadcel *pquad ) const;

	void GetData(
		byte *cel, const quadcel &quad, const NSBitmapImageRep &bitmap ) const;
	bool MotData( const byte *cel, quadcel *pquad ) const;
	void LowestQuad( quadcel *pquad ) const;
	void AddQuad( quadcel *pquad );

	int FrameSizeLimit() const;
	float GetCurrentRMSE() const;
	int GetCurrentQuadOutputSize() const;
	void PrintStatistics( int quadSize ) const;

	// the frame of the player that this one is drawn into, and the last one
	NSBitmapImageRep &BackImage() const { return *images[whichFrame & 1]; }
	const NSBitmapImageRep &LastImage() const {
		return *images[( whichFrame + 1 ) & 1];
	}

	roq                              &file;
	const NSBitmapImageRep           *image = nullptr;
	std::unique_ptr<NSBitmapImageRep> images[2]; // none for the first frame

	int  whichFrame = 0;
	int  slop = 0;       // bytes that the frames before saved
	bool detail = false; // encode quads as well that didn't move

	// of the image, down to whole quads
	int pixelsWide = 0;
	int pixelsHigh = 0;
	int motionStep = 1;

	idList<quadcel> qStatus;

	// in RGB. The cels of codebook4 are made of those of codebook2
	double codebook2[CODEBOOK_SIZE][CEL2_SIZE];
	double codebook4[CODEBOOK_SIZE][CEL4_SIZE];
	byte   fileCodebook[FILE_CODEBOOK_SIZE];
};
