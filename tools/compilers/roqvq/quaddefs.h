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

    The RoQ format

    A frame is cut into quads of 8x8 pixels, and those into four of 4x4 where
    that pays off. A quad comes from one of two codebooks, of 256 cels each,
    or from another place of the frame before, or it stays as it was.

==============================================================================
*/

// how a quad is encoded. The player knows only four codes: DEP and CCC share
// one, as do SLD and PAT, and the size of the quad tells them apart
enum quadStatus_t {
	DEP, // split into four of half the size
	FCC, // copied from around its place in the last frame
	CCC, // four cels of 2x2
	SLD, // a cel of 4x4 at twice its size
	PAT, // a cel of 4x4
	MOT, // nothing moved
	NUM_QUAD_STATUS
};

#define MAXSIZE 16
#define MINSIZE 4

#define RoQ_ID            0x1084
#define RoQ_QUAD_INFO     0x1001
#define RoQ_QUAD_CODEBOOK 0x1002
#define RoQ_QUAD_VQ       0x1011
#define RoQ_QUAD_HANG     0x1013

// what a cel takes, in RGB
const int CEL2_SIZE = 2 * 2 * 3;
const int CEL4_SIZE = 4 * 4 * 3;

const int CODEBOOK_SIZE = 256;

// a 2x2 cel in the file is four brightnesses and two colors, a 4x4 cel is
// four numbers of 2x2 cels
const int FILE_CEL2_SIZE = 6;
const int FILE_CEL4_SIZE = 4;
const int FILE_CEL4_START = CODEBOOK_SIZE * FILE_CEL2_SIZE;
const int FILE_CODEBOOK_SIZE = FILE_CEL4_START + CODEBOOK_SIZE * FILE_CEL4_SIZE;

struct quadcel {
	byte size; // 16, 8 or 4, 0 if it isn't used
	word xat;  // where is it at on the screen
	word yat;

	word domain;    // where to copy from for FCC
	byte patten[5]; // which cel: the first is of 4x4, the others of 2x2

	int   status;
	bool  mark;                 // nothing moved, don't try any harder
	float rsnr;                 // the error of status
	float snr[NUM_QUAD_STATUS]; // the error of each way
};
