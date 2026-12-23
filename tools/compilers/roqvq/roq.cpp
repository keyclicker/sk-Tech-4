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
#include "roq.h"

// On loading this will be noted and converted to 1000 / 30. As with any new
// sound dump avi demos we need to playback at the speed the sound engine dumps
// the audio
const int ROQ_FPS = 30;

roq::roq() = default;

roq::~roq() {
	if ( RoQFile ) {
		fileSystem->CloseFile( RoQFile );
	}
}

/*
================
roq::EncodeStream
================
*/
void roq::EncodeStream( const char *paramInputFile ) {
	if ( !param.InitFromFile( paramInputFile )
		|| param.NumberOfFrames() == 0 ) {
		return;
	}

	common->Printf( "initRoQFile: %s\n", param.RoqFilename() );
	RoQFile = fileSystem->OpenFileWrite( param.RoqFilename() );
	if ( !RoQFile ) {
		common->Error(
			"Unable to open output file %s.\n", param.RoqFilename() );
	}

	encoder = std::make_unique<codec>( *this );

	idStr lastFilename;

	for ( int i = 0; i < param.NumberOfFrames(); i++ ) {
		const idStr filename = param.InputFileName( i );

		if ( filename == lastFilename ) {
			WriteHangFrame();
			continue;
		}

		common->Printf( "loadAndDisplayImage: %s\n", filename.c_str() );
		const NSBitmapImageRep image( filename );
		common->Printf( "loadAndDisplayImage: %dx%d\n", image.pixelsWide(),
			image.pixelsHigh() );

		if ( i == 0 ) {
			InitRoQFile( image );
		}

		encoder->SparseEncode( image );
		lastFilename = filename;
		session->UpdateScreen();
	}

	common->Printf( "closeRoQFile: closing RoQ file\n" );
	fileSystem->CloseFile( RoQFile );
	RoQFile = nullptr;
}

/*
================
roq::WriteChunk
================
*/
void roq::WriteChunk( word id, const byte *data, int size, word flags ) {
	RoQFile->WriteUnsignedShort( id );
	RoQFile->WriteInt( size );
	RoQFile->WriteUnsignedShort( flags );
	RoQFile->Write( data, size );
}

/*
================
roq::InitRoQFile

Writes what comes before the first frame
================
*/
void roq::InitRoQFile( const NSBitmapImageRep &image ) {
	// a chunk without a size
	RoQFile->WriteUnsignedShort( RoQ_ID );
	RoQFile->WriteUnsignedShort( 0xffff );
	RoQFile->WriteUnsignedShort( 0xffff );
	RoQFile->WriteUnsignedShort( ROQ_FPS );

	const int  width = image.pixelsWide();
	const int  height = image.pixelsHigh();
	const byte info[] = {
		byte( width & 0xff ),
		byte( width >> 8 ),
		byte( height & 0xff ),
		byte( height >> 8 ),
		8, // the biggest quad
		0,
		4, // the smallest quad
		0,
	};
	WriteChunk( RoQ_QUAD_INFO, info, sizeof( info ), 0 );
}

/*
================
roq::WriteHangFrame

The last frame stays
================
*/
void roq::WriteHangFrame() {
	WriteChunk( RoQ_QUAD_HANG, nullptr, 0, 0 );
}

/*
================
roq::WriteFrame
================
*/
void roq::WriteFrame(
	const quadcel *pquad, int numQuadCels, const byte *codebook ) {
	const byte *const cels4 = codebook + FILE_CEL4_START;

	//
	// see which cels are in use
	//
	bool use2[CODEBOOK_SIZE] = {};
	bool use4[CODEBOOK_SIZE] = {};

	for ( int i = 0; i < numQuadCels; i++ ) {
		if ( pquad[i].size == 0 || pquad[i].size == 16 ) {
			continue;
		}

		const byte *const patten = pquad[i].patten;
		if ( pquad[i].status == SLD || pquad[i].status == PAT ) {
			use4[patten[0]] = true;
			for ( int j = 0; j < FILE_CEL4_SIZE; j++ ) {
				use2[cels4[patten[0] * FILE_CEL4_SIZE + j]] = true;
			}
		} else if ( pquad[i].status == CCC ) {
			for ( int j = 1; j <= 4; j++ ) {
				use2[patten[j]] = true;
			}
		}
	}

	//
	// leave out the others, and number the rest anew
	//
	idList<byte> smallCodebook;
	byte         index2[CODEBOOK_SIZE] = {};
	byte         index4[CODEBOOK_SIZE] = {};
	int          num2 = 0;
	int          num4 = 0;

	for ( int i = 0; i < CODEBOOK_SIZE; i++ ) {
		if ( use2[i] ) {
			index2[i] = num2++;
			for ( int j = 0; j < FILE_CEL2_SIZE; j++ ) {
				smallCodebook.Append( codebook[i * FILE_CEL2_SIZE + j] );
			}
		}
	}

	for ( int i = 0; i < CODEBOOK_SIZE; i++ ) {
		if ( use4[i] ) {
			index4[i] = num4++;
			for ( int j = 0; j < FILE_CEL4_SIZE; j++ ) {
				smallCodebook.Append( index2[cels4[i * FILE_CEL4_SIZE + j]] );
			}
		}
	}

	common->Printf( "writeFrame: really used %d 2x2 cels\n", num2 );
	common->Printf( "writeFrame: really used %d 4x4 cels\n", num4 );

	// The counts are a byte each in the flags, 0 is 256 for the 2x2 cels.
	// Flags of 0 mean a full codebook, all numbers are as they were then
	const word flags = ( num2 << 8 ) + num4;

	if ( firstFrame || num4 == CODEBOOK_SIZE || ( flags == 0 && num2 > 0 ) ) {
		for ( int i = 0; i < CODEBOOK_SIZE; i++ ) {
			index2[i] = i;
			index4[i] = i;
		}
		WriteChunk( RoQ_QUAD_CODEBOOK, codebook, FILE_CODEBOOK_SIZE, 0 );
		firstFrame = false;
	} else if ( smallCodebook.Num() ) {
		WriteChunk( RoQ_QUAD_CODEBOOK, smallCodebook.Ptr(), smallCodebook.Num(),
			flags );
	}

	//
	// two bits for each quad, in words of eight. What the eight need more
	// follows each word
	//
	idList<byte> data;
	int          onAction = 0;
	unsigned int action = 0;
	int          numActions = 0;

	data.Resize( numQuadCels * 5 );
	data.SetNum( 2, false );

	for ( int i = 0; i < numQuadCels; i++ ) {
		if ( pquad[i].size == 0 || pquad[i].size == 16 ) {
			continue;
		}

		int code = 0;
		switch ( pquad[i].status ) {
			case MOT: code = 0; break;
			case FCC: {
				const int dx = ( pquad[i].domain >> 8 ) - 128 + 8;
				const int dy = ( pquad[i].domain & 0xff ) - 128 + 8;

				if ( dx > 15 || dx < 0 || dy > 15 || dy < 0 ) {
					common->Error( "writeFrame: FCC error %d,%d at %d,%d,%d "
								   "rmse %f\n",
						dx, dy, pquad[i].xat, pquad[i].yat, pquad[i].size,
						pquad[i].snr[FCC] );
				}
				code = 1;
				data.Append( ( dx << 4 ) + dy );
				break;
			}
			case SLD:
			case PAT:
				code = 2;
				data.Append( index4[pquad[i].patten[0]] );
				break;
			case CCC:
				code = 3;
				for ( int j = 1; j <= 4; j++ ) {
					data.Append( index2[pquad[i].patten[j]] );
				}
				break;
			case DEP: code = 3; break;
			default: common->Error( "dead cels in picture\n" );
		}

		action = ( action << 2 ) | code;
		if ( ++numActions == 8 ) {
			data[onAction + 0] = action & 0xff;
			data[onAction + 1] = ( action >> 8 ) & 0xff;

			onAction = data.Num();
			data.Append( 0 );
			data.Append( 0 );
			numActions = 0;
		}
	}

	if ( numActions ) {
		action <<= ( 8 - numActions ) * 2;
		data[onAction + 0] = action & 0xff;
		data[onAction + 1] = ( action >> 8 ) & 0xff;
	}

	common->Printf(
		"writeFrame: outputting %d bytes to RoQ_QUAD_VQ\n", data.Num() );
	WriteChunk( RoQ_QUAD_VQ, data.Ptr(), data.Num(), 0 );
}

/*
================
RoQFileEncode_f
================
*/
void RoQFileEncode_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		common->Printf( "Usage: roq <paramfile>\n" );
		return;
	}

	const int startMsec = Sys_Milliseconds();

	roq encoder;
	encoder.EncodeStream( args.Argv( 1 ) );

	common->Printf( "total encoding time: %i second\n",
		( Sys_Milliseconds() - startMsec ) / 1000 );
}
