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

#include "codec.h"

#include <limits>

#define MIN_SNR 3.0f

// more than any error can be
#define BAD_SNR 9999.0f

// a mean square error that nobody sees
#define MOTION_MIN 1

// a copied quad can come from this many places on each axis
#define MOTION_RANGE 16

#define RMULT 0.2990f // use these for televisions
#define GMULT 0.5870f
#define BMULT 0.1140f

#define RIEMULT -0.16874f
#define RQEMULT 0.50000f
#define GIEMULT -0.33126f
#define GQEMULT -0.41869f
#define BIEMULT 0.50000f
#define BQEMULT -0.08131f

/*
================
glimit
================
*/
static float glimit( const float val ) {
	return idMath::ClampFloat( 0.0f, 255.0f, val );
}

/*
================
RGBDist
================
*/
static int RGBDist( const byte *a, const byte *b ) {
	const int dr = a[0] - b[0];
	const int dg = a[1] - b[1];
	const int db = a[2] - b[2];

	return dr * dr + dg * dg + db * db;
}

/*
================
CelDist

The sum of the square errors
================
*/
static int CelDist( const byte *a, const byte *b, int size ) {
	int dist = 0;

	for ( int i = 0; i < size * size; i++ ) {
		dist += RGBDist( a + i * 4, b + i * 4 );
	}

	return dist;
}

/*
================
Snr

The root of the mean square error
================
*/
static float Snr( int dist, int size ) {
	float snr = dist;
	snr /= size * size;
	return sqrt( snr );
}

/*
================
StoreRGB
================
*/
static void StoreRGB( byte *pixel, const double *rgb ) {
	pixel[0] = (byte)rgb[0];
	pixel[1] = (byte)rgb[1];
	pixel[2] = (byte)rgb[2];
	pixel[3] = 255;
}

/*
================
Sort

Shell sort, the highest first
================
*/
static void Sort( float *list, int *intIndex, int numElements ) {
	const int STRIDE_FACTOR = 3;
	int       stride = 1;

	while ( stride <= numElements ) {
		stride = stride * STRIDE_FACTOR + 1;
	}

	while ( stride > STRIDE_FACTOR - 1 ) {
		stride /= STRIDE_FACTOR;

		for ( int c = stride; c < numElements; c++ ) {
			for ( int d = c - stride; d >= 0 && list[d] < list[d + stride];
				d -= stride ) {
				idSwap( list[d], list[d + stride] );
				idSwap( intIndex[d], intIndex[d + stride] );
			}
		}
	}
}

/*
================
codec::codec
================
*/
codec::codec( roq &file )
	: file( file ), codebook2{}, codebook4{}, fileCodebook{} {}

/*
================
codec::InitImages

Cuts the frame into quads: each one is followed by the four it can be split
into, whole columns of them down to MINSIZE
================
*/
void codec::InitImages( const NSBitmapImageRep &frame ) {
	const int wide = frame.pixelsWide() & ~( MAXSIZE - 1 );
	const int high = frame.pixelsHigh() & ~( MAXSIZE - 1 );

	if ( wide == 0 || high == 0 ) {
		common->Error( "roqvq: a frame has to be 16x16 at least\n" );
	}
	if ( images[0] && ( wide != pixelsWide || high != pixelsHigh ) ) {
		common->Error( "roqvq: all frames have to be of the same size\n" );
	}

	image = &frame;
	pixelsWide = wide;
	pixelsHigh = high;

	// the player copies from twice as far in such a wide image
	motionStep = frame.pixelsWide() == frame.pixelsHigh() * 4 ? 2 : 1;

	qStatus.SetNum( 0, false );
	for ( int y = 0; y < pixelsHigh; y += MAXSIZE ) {
		for ( int x = 0; x < pixelsWide; x += MAXSIZE ) {
			QuadX( x, y, MAXSIZE );
		}
	}
}

/*
================
codec::QuadX
================
*/
void codec::QuadX( int startX, int startY, int quadSize ) {
	quadcel &quad = qStatus.Alloc();
	quad = quadcel();
	quad.size = quadSize;
	quad.xat = startX;
	quad.yat = startY;

	if ( quadSize != MINSIZE ) {
		const int size = quadSize / 2;

		QuadX( startX, startY, size );
		QuadX( startX + size, startY, size );
		QuadX( startX, startY + size, size );
		QuadX( startX + size, startY + size, size );
	}
}

/*
================
codec::GetData
================
*/
void codec::GetData(
	byte *cel, const quadcel &quad, const NSBitmapImageRep &bitmap ) const {
	for ( int y = 0; y < quad.size; y++ ) {
		memcpy( cel, bitmap.Pixel( quad.xat, quad.yat + y ), quad.size * 4 );
		cel += quad.size * 4;
	}
}

/*
================
codec::Segment

Makes codebooks for the frame, codebook4 of the quads with the worst error
and codebook2 of what is in codebook4
================
*/
void codec::Segment() {
	idList<byte>  cels;
	idList<float> weights;

	cels.Resize( pixelsWide * pixelsHigh * 3 );
	weights.Resize( pixelsWide * pixelsHigh / ( 4 * 4 ) );

	for ( const quadcel &quad : qStatus ) {
		if ( quad.size != 8 || quad.rsnr < MIN_SNR * 4 ) {
			continue;
		}

		for ( int cel = 0; cel < 4; cel++ ) {
			const int startX = quad.xat + ( cel & 1 ) * 4;
			const int startY = quad.yat + ( cel >> 1 ) * 4;

			for ( int i = 0; i < 16; i++ ) {
				const byte *const pixel =
					image->Pixel( startX + ( i & 3 ), startY + ( i >> 2 ) );
				cels.Append( pixel[0] );
				cels.Append( pixel[1] );
				cels.Append( pixel[2] );
			}
			weights.Append( quad.rsnr == BAD_SNR ? 1.0f : quad.rsnr );
		}
	}
	common->Printf( "segment: %d 4x4 cels to vq\n", weights.Num() );

	memset( codebook2, 0, sizeof( codebook2 ) );
	memset( codebook4, 0, sizeof( codebook4 ) );

	VQ( weights.Num(), CEL4_SIZE, cels.Ptr(), weights.Ptr(), codebook4[0],
		true );

	cels.SetNum( 0, false );
	weights.SetNum( 0, false );

	for ( const double ( &cel4 )[CEL4_SIZE] : codebook4 ) {
		for ( int cel = 0; cel < 4; cel++ ) {
			const double *const corner =
				cel4 + ( cel >> 1 ) * 2 * 12 + ( cel & 1 ) * 2 * 3;

			for ( int y = 0; y < 2; y++ ) {
				for ( int i = 0; i < 2 * 3; i++ ) {
					cels.Append( (byte)corner[y * 12 + i] );
				}
			}
			weights.Append( 1.0f );
		}
	}
	common->Printf( "segment: %d 2x2 cels to vq\n", weights.Num() );

	VQ( weights.Num(), CEL2_SIZE, cels.Ptr(), weights.Ptr(), codebook2[0],
		false );

	//
	// the 2x2 cels lose most of their color in the file
	//
	byte *out = fileCodebook;

	for ( const double ( &cel2 )[CEL2_SIZE] : codebook2 ) {
		float fcr = 0;
		float fcb = 0;

		for ( int i = 0; i < 4; i++ ) {
			const float r = cel2[i * 3 + 0];
			const float g = cel2[i * 3 + 1];
			const float b = cel2[i * 3 + 2];

			fcr += RIEMULT * r;
			fcr += GIEMULT * g;
			fcr += BIEMULT * b;

			fcb += RQEMULT * r;
			fcb += GQEMULT * g;
			fcb += BQEMULT * b;

			*out++ = (byte)glimit( RMULT * r + GMULT * g + BMULT * b + 0.5f );
		}

		*out++ = (byte)glimit( fcr / 4 + 128.5f );
		*out++ = (byte)glimit( fcb / 4 + 128.5f );
	}

	//
	// the 4x4 cels are the numbers of 2x2 cels
	//
	for ( int i = 0; i < CODEBOOK_SIZE * 4; i++ ) {
		*out++ = BestCodeword( &cels[i * CEL2_SIZE], CEL2_SIZE, codebook2[0] );
	}

	//
	// go on with what the player will see
	//
	for ( int i = 0; i < CODEBOOK_SIZE; i++ ) {
		const byte *const in = fileCodebook + i * FILE_CEL2_SIZE;
		const float       cb = in[4] - 128.0f;
		const float       cr = in[5] - 128.0f;

		for ( int j = 0; j < 4; j++ ) {
			const float   y = in[j];
			double *const rgb = codebook2[i] + j * 3;

			rgb[0] = glimit( y + 1.40200f * cr );
			rgb[1] = glimit( y - 0.34414f * cb - 0.71414f * cr );
			rgb[2] = glimit( y + 1.77200f * cb );
		}
	}

	const byte *in = fileCodebook + FILE_CEL4_START;

	for ( double ( &cel4 )[CEL4_SIZE] : codebook4 ) {
		for ( int cel = 0; cel < 4; cel++ ) {
			const double *const cel2 = codebook2[*in++];
			double *const       corner =
				cel4 + ( cel >> 1 ) * 2 * 12 + ( cel & 1 ) * 2 * 3;

			for ( int i = 0; i < 2 * 3; i++ ) {
				corner[i] = cel2[i];
				corner[12 + i] = cel2[6 + i];
			}
		}
	}
}

/*
================
codec::BestCodeword
================
*/
int codec::BestCodeword(
	const byte *vector, int dimension, const double *codebook ) const {
	double bestDist = std::numeric_limits<double>::infinity();
	int    bestIndex = -1;

	for ( int i = 0; i < CODEBOOK_SIZE; i++ ) {
		const double *const cel = codebook + i * dimension;
		double              dist = 0.0;

		for ( int x = 0; x < dimension && dist < bestDist; x++ ) {
			dist += ( cel[x] - vector[x] ) * ( cel[x] - vector[x] );
		}

		if ( dist < bestDist ) {
			bestDist = dist;
			bestIndex = i;
		}
	}

	return bestIndex;
}

/*
================
codec::VqData8

A 4x4 cel for the quad at half its size
================
*/
void codec::VqData8( const byte *cel, quadcel *pquad ) const {
	byte small[CEL4_SIZE];
	byte big[8 * 8 * 4];

	for ( int i = 0; i < 16; i++ ) {
		const byte *const corner = cel + ( i >> 2 ) * 64 + ( i & 3 ) * 8;

		for ( int j = 0; j < 3; j++ ) {
			small[i * 3 + j] =
				( corner[j] + corner[j + 4] + corner[j + 32] + corner[j + 36] )
				/ 4;
		}
	}

	pquad->patten[0] = BestCodeword( small, CEL4_SIZE, codebook4[0] );

	for ( int y = 0; y < 8; y++ ) {
		for ( int x = 0; x < 8; x++ ) {
			StoreRGB( big + ( y * 8 + x ) * 4,
				codebook4[pquad->patten[0]] + ( y / 2 * 4 + x / 2 ) * 3 );
		}
	}

	pquad->snr[SLD] = Snr( CelDist( cel, big, 8 ), 8 ) + 1.0;
}

/*
================
codec::VqData4
================
*/
void codec::VqData4( const byte *cel, quadcel *pquad ) const {
	byte rgb[CEL4_SIZE];
	byte out[4 * 4 * 4];

	for ( int i = 0; i < 16; i++ ) {
		memcpy( rgb + i * 3, cel + i * 4, 3 );
	}

	pquad->patten[0] = BestCodeword( rgb, CEL4_SIZE, codebook4[0] );

	for ( int i = 0; i < 16; i++ ) {
		StoreRGB( out + i * 4, codebook4[pquad->patten[0]] + i * 3 );
	}

	pquad->snr[PAT] = Snr( CelDist( cel, out, 4 ), 4 );
}

/*
================
codec::VqData2
================
*/
void codec::VqData2( const byte *cel, quadcel *pquad ) const {
	byte out[4 * 4 * 4];

	for ( int corner = 0; corner < 4; corner++ ) {
		const int start = ( corner >> 1 ) * 2 * 16 + ( corner & 1 ) * 2 * 4;
		byte      rgb[CEL2_SIZE];

		for ( int i = 0; i < 4; i++ ) {
			memcpy(
				rgb + i * 3, cel + start + ( i >> 1 ) * 16 + ( i & 1 ) * 4, 3 );
		}

		const int best = BestCodeword( rgb, CEL2_SIZE, codebook2[0] );
		pquad->patten[corner + 1] = best;

		for ( int i = 0; i < 4; i++ ) {
			StoreRGB( out + start + ( i >> 1 ) * 16 + ( i & 1 ) * 4,
				codebook2[best] + i * 3 );
		}
	}

	pquad->snr[CCC] = Snr( CelDist( cel, out, 4 ), 4 );
}

/*
================
codec::MotData

Returns true if there is no need for anything else
================
*/
bool codec::MotData( const byte *cel, quadcel *pquad ) const {
	byte old[8 * 8 * 4];

	GetData( old, *pquad, BackImage() );

	const int dist = CelDist( cel, old, pquad->size );
	pquad->snr[MOT] = Snr( dist, pquad->size );

	return dist / ( pquad->size * pquad->size ) <= MOTION_MIN;
}

/*
================
codec::FvqData

Looks for the quad in the last frame. Not at the borders, where some of the
places are outside.
================
*/
void codec::FvqData( const byte *cel, quadcel *pquad ) const {
	const NSBitmapImageRep &last = LastImage();
	const int               size = pquad->size;
	const int               range = MOTION_RANGE / 2 * motionStep;
	const int               lowX = pquad->xat - range + motionStep;
	const int               lowY = pquad->yat - range + motionStep;

	pquad->snr[FCC] = BAD_SNR;
	if ( lowX + size > pixelsWide || lowY + size > pixelsHigh ) {
		return;
	}

	int bestDist = std::numeric_limits<int>::max();

	for ( int x = lowX; x <= pquad->xat + range; x += motionStep ) {
		for ( int y = lowY; y <= pquad->yat + range; y += motionStep ) {
			if ( x < 0 || x + size > pixelsWide || y < 0
				|| y + size > pixelsHigh ) {
				continue;
			}

			int dist = 0;
			for ( int row = 0; row < size && dist <= bestDist; row++ ) {
				const byte *const a = cel + row * size * 4;
				const byte *const b = last.Pixel( x, y + row );

				for ( int i = 0; i < size; i++ ) {
					dist += RGBDist( a + i * 4, b + i * 4 );
				}
			}

			if ( dist < bestDist ) {
				bestDist = dist;

				const int dx = ( pquad->xat - x ) / motionStep + 128;
				const int dy = ( pquad->yat - y ) / motionStep + 128;
				pquad->domain = ( dx << 8 ) + dy;
			}
		}
	}

	pquad->snr[FCC] = Snr( bestDist, size );
}

/*
================
codec::LowestQuad
================
*/
void codec::LowestQuad( quadcel *pquad ) const {
	pquad->status = MOT;

	for ( int i = MOT - 1; i > DEP; i-- ) {
		if ( pquad->snr[i] < pquad->snr[pquad->status] ) {
			pquad->status = i;
		}
	}
	pquad->rsnr = pquad->snr[pquad->status];

	if ( pquad->mark ) {
		pquad->status = MOT;
	}
}

/*
================
codec::GetCurrentQuadOutputSize
================
*/
int codec::GetCurrentQuadOutputSize() const {
	static const int numBits[NUM_QUAD_STATUS] = {
		2,  // DEP
		10, // FCC
		34, // CCC
		10, // SLD
		10, // PAT
		2,  // MOT
	};
	int totalBits = 0;

	for ( const quadcel &quad : qStatus ) {
		if ( quad.size && quad.size < 16 ) {
			totalBits += numBits[quad.status];
		}
	}

	return totalBits / 8 + 2;
}

/*
================
codec::GetCurrentRMSE
================
*/
float codec::GetCurrentRMSE() const {
	double total = 0;
	int    count = 0;

	for ( const quadcel &quad : qStatus ) {
		if ( quad.status != DEP && ( quad.size == 8 || quad.size == 4 ) ) {
			const int weight = quad.size == 8 ? 4 : 1;
			total += quad.rsnr * weight;
			count += weight;
		}
	}

	return count ? total / count : 0;
}

/*
================
codec::AddQuad

Splits a quad of 8x8 if that makes it better
================
*/
void codec::AddQuad( quadcel *pquad ) {
	quadcel *const parts = pquad + 1;
	float          newsnr = 0;
	int            numMot = 0;

	for ( int i = 0; i < 4; i++ ) {
		byte cel[4 * 4 * 4];

		parts[i].size = 4;
		GetData( cel, parts[i], *image );
		VqData4( cel, &parts[i] );
		VqData2( cel, &parts[i] );

		if ( images[0] ) {
			FvqData( cel, &parts[i] );
			if ( MotData( cel, &parts[i] ) && !detail ) {
				parts[i].mark = true;
			}
		}

		LowestQuad( &parts[i] );
		newsnr += parts[i].rsnr;
		numMot += parts[i].status == MOT;
	}
	newsnr /= 4;

	LowestQuad( pquad );
	if ( numMot == 4 ) {
		newsnr = BAD_SNR;
		pquad->status = MOT;
	}

	if ( pquad->rsnr > newsnr ) {
		pquad->status = DEP;
		pquad->rsnr = 0;
		return;
	}

	for ( int i = 0; i < 4; i++ ) {
		parts[i].status = DEP;
		parts[i].size = 0;
	}
}

/*
================
codec::FrameSizeLimit
================
*/
int codec::FrameSizeLimit() const {
	const roqParam &param = file.Param();
	int             size = 56 * 1024;

	if ( param.NumberOfFrames() > 2 ) {
		size = images[0] ? param.NormalFrameSize() : param.FirstFrameSize();
		if ( param.HasSound() && images[0] ) {
			size = Min( size, 6000 );
		}
	}

	size = Min( size + slop / 50, 64000 );
	if ( images[0] ) {
		size = Min( size, param.NormalFrameSize() * 2 );
	}

	return size;
}

/*
================
codec::PrintStatistics
================
*/
void codec::PrintStatistics( int quadSize ) const {
	int num[NUM_QUAD_STATUS] = {};

	for ( const quadcel &quad : qStatus ) {
		if ( quad.size == quadSize ) {
			num[quad.status]++;
		}
	}

	common->Printf( "sparseEncode: for %dx%d CCC = %d, FCC = %d, MOT = %d, "
					"SLD = %d, PAT = %d\n",
		quadSize, quadSize, num[CCC], num[FCC], num[MOT], num[SLD], num[PAT] );
}

/*
================
codec::SparseEncode

Starts with quads of 8x8, and splits the worst ones as long as there is room
================
*/
void codec::SparseEncode( const NSBitmapImageRep &frame ) {
	byte cel[8 * 8 * 4];

	InitImages( frame );

	const int fsize = FrameSizeLimit();
	detail = false;

	//
	// see what the last two frames are good for
	//
	for ( quadcel &quad : qStatus ) {
		for ( float &snr : quad.snr ) {
			snr = BAD_SNR;
		}

		if ( quad.size == 16 ) {
			continue;
		}
		if ( quad.size == 4 ) {
			quad.size = 0;
			continue;
		}

		if ( images[0] ) {
			GetData( cel, quad, *image );
			quad.mark = MotData( cel, &quad );
			if ( !quad.mark ) {
				FvqData( cel, &quad );
			}
		}
		LowestQuad( &quad );
	}

	common->Printf(
		"sparseEncode: rmse of quad0 is %f, size is %d (meant to be %d)\n",
		GetCurrentRMSE(), GetCurrentQuadOutputSize(), fsize );

	//
	// make the codebooks for the rest
	//
	Segment();

	for ( quadcel &quad : qStatus ) {
		if ( quad.size == 8 && !quad.mark && quad.snr[MOT] > 0 ) {
			GetData( cel, quad, *image );
			VqData8( cel, &quad );
			LowestQuad( &quad );
		}
	}

	common->Printf(
		"sparseEncode: rmse of quad0 is %f, size is %d (meant to be %d)\n",
		GetCurrentRMSE(), GetCurrentQuadOutputSize(), fsize );

	//
	// split them, the worst first
	//
	idList<float> flist;
	idList<int>   ilist;

	for ( int i = 0; i < qStatus.Num(); i++ ) {
		if ( qStatus[i].size && qStatus[i].status != DEP ) {
			flist.Append( qStatus[i].rsnr );
			ilist.Append( i );
		}
	}
	Sort( flist.Ptr(), ilist.Ptr(), flist.Num() );

	for ( int i = 0; i < ilist.Num(); i++ ) {
		if ( GetCurrentQuadOutputSize() >= fsize || flist[i] <= 0
			|| qStatus[ilist[i]].mark ) {
			break;
		}
		AddQuad( &qStatus[ilist[i]] );
	}

	// if there is still room, those that hardly moved
	for ( int i = 0; i < ilist.Num() && GetCurrentQuadOutputSize() < fsize;
		i++ ) {
		quadcel &quad = qStatus[ilist[i]];

		if ( quad.mark ) {
			quad.mark = false;
			GetData( cel, quad, *image );
			VqData8( cel, &quad );
			FvqData( cel, &quad );
			LowestQuad( &quad );
			if ( quad.rsnr <= MIN_SNR ) {
				break;
			}
		}
	}

	detail = true;
	for ( int i = 0; i < ilist.Num(); i++ ) {
		if ( GetCurrentQuadOutputSize() >= fsize || flist[i] <= 0 ) {
			break;
		}
		AddQuad( &qStatus[ilist[i]] );
	}

	//
	// done, what is left of the size is for the next frames
	//
	const roqParam &param = file.Param();
	const int       size = GetCurrentQuadOutputSize();

	slop +=
		( images[0] ? param.NormalFrameSize() : param.FirstFrameSize() ) - size;

	common->Printf(
		"sparseEncode: rmse of frame %d is %f, size is %d, slop = %d\n",
		whichFrame, GetCurrentRMSE(), size, slop );
	PrintStatistics( 8 );
	PrintStatistics( 4 );

	file.WriteFrame( qStatus.Ptr(), qStatus.Num(), fileCodebook );
	MakePreviousImage();

	image = nullptr;
	whichFrame++;
}

/*
================
codec::MakePreviousImage

Draws the frame like the player will
================
*/
void codec::MakePreviousImage() {
	const bool firstFrame = !images[0];

	if ( firstFrame ) {
		images[0] =
			std::make_unique<NSBitmapImageRep>( pixelsWide, pixelsHigh );
		images[1] =
			std::make_unique<NSBitmapImageRep>( pixelsWide, pixelsHigh );
	}

	NSBitmapImageRep       &back = BackImage();
	const NSBitmapImageRep &last = LastImage();

	for ( const quadcel &quad : qStatus ) {
		switch ( quad.status ) {
			case FCC: {
				const int fromX =
					quad.xat - ( ( quad.domain >> 8 ) - 128 ) * motionStep;
				const int fromY =
					quad.yat - ( ( quad.domain & 0xff ) - 128 ) * motionStep;

				for ( int y = 0; y < quad.size; y++ ) {
					memcpy( back.Pixel( quad.xat, quad.yat + y ),
						last.Pixel( fromX, fromY + y ), quad.size * 4 );
				}
				break;
			}

			case SLD:
			case PAT: {
				const double *const rgb = codebook4[quad.patten[0]];
				const int           scale = quad.size / 4;

				for ( int y = 0; y < quad.size; y++ ) {
					for ( int x = 0; x < quad.size; x++ ) {
						StoreRGB( back.Pixel( quad.xat + x, quad.yat + y ),
							rgb + ( y / scale * 4 + x / scale ) * 3 );
					}
				}
				break;
			}

			case CCC:
				for ( int i = 0; i < 16; i++ ) {
					const int x = i & 3;
					const int y = i >> 2;
					const int corner = ( y >> 1 ) * 2 + ( x >> 1 );

					StoreRGB( back.Pixel( quad.xat + x, quad.yat + y ),
						codebook2[quad.patten[corner + 1]]
							+ ( ( y & 1 ) * 2 + ( x & 1 ) ) * 3 );
				}
				break;

			default: break;
		}
	}

	if ( firstFrame ) {
		*images[1] = *images[0];
	}
}

/*
================
VectorDist

Gives up as soon as it is more than maxDist
================
*/
static double VectorDist(
	const byte *a, const byte *b, int dimension, float maxDist ) {
	double dist = 0.0;

	for ( int i = 0; i < dimension; i += 3 ) {
		dist += idMath::Sqrt16( RGBDist( a + i, b + i ) );
		if ( dist > maxDist ) {
			break;
		}
	}

	return dist;
}

/*
================
codec::VQ

Reduces the vectors to a codebook: as long as there are too many, the one goes
that is closest to another, by the weight of both. optimize looks only at the
next vectors for a close one, not at all of them.
================
*/
void codec::VQ( int numEntries, int dimension, const byte *vectors,
	float *weights, double *codebook, bool optimize ) {
	struct pair_t {
		int   index;
		int   other;
		float dist;
	};

	const int startMsec = Sys_Milliseconds();

	idList<bool>   inuse;
	idList<pair_t> pairs;
	int            numFinalEntries = numEntries;

	inuse.AssureSize( numEntries, true );
	pairs.Resize( numEntries );

	// get rid of identical entries
	if ( numEntries > CODEBOOK_SIZE ) {
		for ( int i = 0; i < numEntries - 1; i++ ) {
			for ( int j = i + 1; inuse[i] && j < numEntries; j++ ) {
				if ( inuse[j]
					&& !memcmp( vectors + i * dimension,
						vectors + j * dimension, dimension ) ) {
					inuse[j] = false;
					weights[i] += weights[j];
					numFinalEntries--;
				}
			}
		}
	}

	while ( numFinalEntries > CODEBOOK_SIZE ) {
		//
		// the closest pair of those found before
		//
		pair_t best = { -1, -1, std::numeric_limits<float>::infinity() };

		for ( const pair_t &pair : pairs ) {
			if ( inuse[pair.index] && inuse[pair.other]
				&& pair.dist < best.dist ) {
				best = pair;
			}
		}

		//
		// find new ones. A pair is noted if it is the closest so far
		//
		if ( best.index == -1 ) {
			double bestDist = std::numeric_limits<double>::infinity();

			int range = numEntries;
			if ( optimize ) {
				if ( numFinalEntries > 8192 ) {
					range = 32;
				} else if ( numFinalEntries > 4096 ) {
					range = 64;
				} else if ( numFinalEntries > 2048 ) {
					range = 128;
				} else if ( numFinalEntries > 1024 ) {
					range = 256;
				} else if ( numFinalEntries > 512 ) {
					range = 512;
				}
			}

			pairs.SetNum( 0, false );

			for ( ; best.index == -1; range *= 2 ) {
				for ( int i = 0; i < numEntries - 1; i++ ) {
					if ( !inuse[i] ) {
						continue;
					}

					const int end = Min( i + range, numEntries );
					for ( int j = i + 1; j < end; j++ ) {
						if ( !inuse[j] ) {
							continue;
						}

						const double weight = weights[i] * weights[j];
						const double dist = VectorDist( vectors + i * dimension,
												vectors + j * dimension,
												dimension, bestDist / weight )
							* weight;

						if ( dist < bestDist ) {
							bestDist = dist;
							best = { i, j, (float)dist };
						}
					}

					if ( optimize && best.index != -1 ) {
						pairs.Append( best );
					}
				}
			}
		}

		//
		// and lose one
		//
		inuse[best.index] = false;
		weights[best.other] += weights[best.index];
		numFinalEntries--;

		if ( ( numFinalEntries & 511 ) == 0 ) {
			common->Printf(
				"VQ: has %d entries to process\n", numFinalEntries );
			session->UpdateScreen();
		}
	}

	for ( int i = 0; i < numEntries; i++ ) {
		if ( inuse[i] ) {
			for ( int x = 0; x < dimension; x++ ) {
				*codebook++ = vectors[i * dimension + x];
			}
		}
	}

	common->Printf( "VQ took %i msec\n", Sys_Milliseconds() - startMsec );
}
