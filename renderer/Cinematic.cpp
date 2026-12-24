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

#include "../idlib/precompiled.h"

#include "tr_local.h"

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <vector>

/*
==============================================================================

    RoQ videos

    A file is chunks: the size of the picture, then code books and frames.
    A code book has cells of 2x2 pixels, and cells of 4x4 made of those. A
    frame says for each 8x8 pixels where they come from: from the frame before
    the last one, from another place in the last one, from a cell drawn at
    twice its size, or from four 4x4 parts that can do the same.

    Nothing in the file is trusted, a damaged one ends early.

==============================================================================
*/

using rgba_t = std::array<byte, 4>;

struct yuv_t {
	byte y, u, v;
};

class idCinematicLocal : public idCinematic {
public:
	~idCinematicLocal() override;

	bool InitFromFile( const char *qpath, bool looping ) override;
	cinData_t ImageForTime( int milliseconds ) override;
	int AnimationLength() override;
	void Close() override;
	void ResetTime( int time ) override;

private:
	static constexpr int FILE_HEADER_SIZE = 8;
	static constexpr int CHUNK_HEADER_SIZE = 8;
	static constexpr int MAX_DIMENSION = 4096;

	enum chunk_t {
		ROQ_FILE = 0x1084,
		ROQ_QUAD_INFO = 0x1001,
		ROQ_CODEBOOK = 0x1002,
		ROQ_QUAD_VQ = 0x1011,
		ROQ_QUAD_JPEG = 0x1012,
		ROQ_QUAD_HANG = 0x1013,
		ROQ_PACKET = 0x1030,
		ZA_SOUND_MONO = 0x1020,
		ZA_SOUND_STEREO = 0x1021
	};

	// the pixels of the code book, cells drawn at twice their size too
	struct codeBook_t {
		rgba_t cells2[256][2 * 2];
		rgba_t cells4[256][4 * 4];
		rgba_t cells8[256][8 * 8];
	};

	// reads the bytes of a chunk, zeros after its end
	struct reader_t {
		const byte *pos;
		const byte *end;

		int Byte() { return pos < end ? *pos++ : 0; }
		int Word() {
			const int low = Byte();
			return low | Byte() << 8;
		}
	};

	idFile     *iFile = nullptr;
	cinStatus_t status = FMV_EOF;
	bool        looping = false;
	float       frameRate = 0.0f;
	int         startTime = 0;
	int         numQuads = -1; // frames so far, -1 before the size is known

	// Two pictures one after the other, the last frame and the one before.
	// Even frames are in the first one
	std::vector<rgba_t> image;
	const rgba_t       *shown = nullptr; // null before the first frame
	int                 width = 0;
	int                 height = 0;

	std::vector<codeBook_t> codeBook; // a single one, it is large
	std::vector<byte>       data;     // of the current chunk

	int NumPixels() const { return width * height; }

	bool ReadChunk();
	void ParseChunk( int type, int flags );
	void Rewind();
	void PlayUntilFrame();

	void ParseQuadInfo();
	void ParseCodeBook( int flags );
	void ParseFrame( int flags );
	void ParseJpeg();
	void RepeatFrame();

	void CopyMoved( int start, int size, int vector, int flags );
	void CopyCell( int start, int size, const rgba_t *cell );
};

/*
==============
idCinematic
==============
*/
idCinematic *idCinematic::Alloc() {
	return new idCinematicLocal;
}

idCinematic::~idCinematic() = default;

bool idCinematic::InitFromFile( const char *qpath, bool looping ) {
	return false;
}

int idCinematic::AnimationLength() {
	return 0;
}

void idCinematic::ResetTime( int milliseconds ) {}

cinData_t idCinematic::ImageForTime( int milliseconds ) {
	return cinData_t();
}

void idCinematic::Close() {}

//===========================================

idCinematicLocal::~idCinematicLocal() {
	Close();
}

/*
==============
idCinematicLocal::InitFromFile
==============
*/
bool idCinematicLocal::InitFromFile( const char *qpath, bool amilooping ) {
	Close();

	idStr fileName = qpath;
	if ( fileName.Find( '/' ) == -1 && fileName.Find( '\\' ) == -1 ) {
		fileName = va( "video/%s", qpath );
	}

	iFile = fileSystem->OpenFileRead( fileName );
	if ( !iFile ) {
		return false;
	}

	byte header[FILE_HEADER_SIZE] = {};
	iFile->Read( header, sizeof( header ) );
	if ( ( header[0] | header[1] << 8 ) != ROQ_FILE ) {
		Close();
		return false;
	}

	frameRate = header[6];
	if ( frameRate == 32.0f ) {
		frameRate = 1000.0f / 32.0f;
	} else if ( frameRate == 0.0f ) {
		frameRate = 30.0f;
	}

	looping = amilooping;
	startTime = 0;
	numQuads = -1;
	codeBook.resize( 1 );

	// have the first frame
	status = FMV_PLAY;
	ImageForTime( 0 );
	status = looping ? FMV_PLAY : FMV_IDLE;
	return true;
}

/*
==============
idCinematicLocal::Close
==============
*/
void idCinematicLocal::Close() {
	if ( iFile ) {
		fileSystem->CloseFile( iFile );
		iFile = nullptr;
	}

	status = FMV_EOF;
	shown = nullptr;
	width = height = 0;

	// give the memory back
	image = {};
	codeBook = {};
	data = {};
}

/*
==============
idCinematicLocal::AnimationLength

Only the end of the file tells
==============
*/
int idCinematicLocal::AnimationLength() {
	return 100000;
}

/*
==============
idCinematicLocal::ResetTime
==============
*/
void idCinematicLocal::ResetTime( int time ) {
	startTime = backEnd.viewDef ? 1000 * backEnd.viewDef->floatTime : -1;
	status = iFile ? FMV_PLAY : FMV_EOF;
}

/*
==============
idCinematicLocal::Rewind
==============
*/
void idCinematicLocal::Rewind() {
	iFile->Seek( FILE_HEADER_SIZE, FS_SEEK_SET );
	numQuads = -1;
	status = FMV_LOOPED;
}

/*
==============
idCinematicLocal::PlayUntilFrame

Until there is something to show, or the file ends without
==============
*/
void idCinematicLocal::PlayUntilFrame() {
	while ( !shown && status == FMV_PLAY ) {
		if ( !ReadChunk() ) {
			status = FMV_EOF;
		}
	}
}

/*
==============
idCinematicLocal::ImageForTime
==============
*/
cinData_t idCinematicLocal::ImageForTime( int thisTime ) {
	cinData_t cinData = {};

	thisTime = Max( thisTime, 0 );

	if ( r_skipROQ.GetBool() || status == FMV_EOF || status == FMV_IDLE ) {
		return cinData;
	}

	if ( !shown || startTime == -1 ) {
		if ( startTime == -1 ) {
			Rewind();
		}
		startTime = thisTime;
	}

	const int frame = Max(
		0, static_cast<int>( ( thisTime - startTime ) * frameRate / 1000.0f ) );

	if ( frame < numQuads ) {
		Rewind();
		shown = nullptr;
	}

	status = FMV_PLAY;
	if ( !shown ) {
		PlayUntilFrame();
	} else {
		while ( frame != numQuads && status == FMV_PLAY ) {
			if ( !ReadChunk() ) {
				status = FMV_EOF;
			}
		}
	}

	if ( status == FMV_EOF ) {
		if ( looping ) {
			// the last frame stays for one more
			Rewind();
			status = FMV_PLAY;
			PlayUntilFrame();
			startTime = thisTime;
		} else {
			status = FMV_IDLE;
		}
	}

	cinData.imageWidth = width;
	cinData.imageHeight = height;
	cinData.status = status;
	cinData.image = shown ? shown->data() : nullptr;
	return cinData;
}

/*
==============
idCinematicLocal::ReadChunk

Returns false when nothing comes after it
==============
*/
bool idCinematicLocal::ReadChunk() {
	byte header[CHUNK_HEADER_SIZE];
	if ( iFile->Read( header, sizeof( header ) ) != sizeof( header ) ) {
		return false;
	}

	const int type = header[0] | header[1] << 8;
	const int size = header[2] | header[3] << 8 | header[4] << 16;
	const int flags = header[6] | header[7] << 8;

	// has more chunks in it, and they are the next ones
	if ( type == ROQ_PACKET ) {
		return true;
	}

	if ( iFile->Tell() + size > iFile->Length() ) {
		return false;
	}

	data.resize( size );
	if ( iFile->Read( data.data(), size ) != size ) {
		return false;
	}

	ParseChunk( type, flags );

	// the last frame is shown once, the next time starts over
	return status != FMV_EOF && iFile->Tell() < iFile->Length();
}

/*
==============
idCinematicLocal::ParseChunk
==============
*/
void idCinematicLocal::ParseChunk( int type, int flags ) {
	switch ( type ) {
		case ROQ_QUAD_INFO: ParseQuadInfo(); break;
		case ROQ_CODEBOOK: ParseCodeBook( flags ); break;
		case ROQ_QUAD_VQ: ParseFrame( flags ); break;
		case ROQ_QUAD_JPEG: ParseJpeg(); break;
		case ROQ_QUAD_HANG: RepeatFrame(); break;

		// the sound is in a file of its own
		case ZA_SOUND_MONO:
		case ZA_SOUND_STEREO: break;

		default: status = FMV_EOF; break;
	}
}

/*
==============
idCinematicLocal::ParseQuadInfo
==============
*/
void idCinematicLocal::ParseQuadInfo() {
	if ( numQuads == -1 ) {
		reader_t  info = { data.data(), data.data() + data.size() };
		const int newWidth = info.Word();
		const int newHeight = info.Word();

		if ( newWidth < 1 || newWidth > MAX_DIMENSION || newHeight < 1
			|| newHeight > MAX_DIMENSION ) {
			common->Warning( "'%s' is %i x %i pixels", iFile->GetName(),
				newWidth, newHeight );
			status = FMV_EOF;
			return;
		}

		if ( newWidth != width || newHeight != height ) {
			width = newWidth;
			height = newHeight;
			shown = nullptr;
			image.assign( NumPixels() * 2, rgba_t() );
		}
	}

	if ( numQuads != 1 ) {
		numQuads = 0;
	}
}

/*
==============
RoQ_ToRGBA
==============
*/
static rgba_t RoQ_ToRGBA( const yuv_t &color ) {
	// 26.6 fixed point
	constexpr float UB = ( 1.77200f / 2.0f ) * 64.0f + 0.5f;
	constexpr float VR = ( 1.40200f / 2.0f ) * 64.0f + 0.5f;
	constexpr float UG = ( 0.34414f / 2.0f ) * 64.0f + 0.5f;
	constexpr float VG = ( 0.71414f / 2.0f ) * 64.0f + 0.5f;
	constexpr int   HALF = 1 << 5;

	const float u = static_cast<float>( 2 * color.u - 255 );
	const float v = static_cast<float>( 2 * color.v - 255 );
	const int   y = color.y << 6 | color.y >> 2;

	const int r = y + static_cast<int>( VR * v + HALF );
	const int g =
		y + static_cast<int>( -UG * u ) + static_cast<int>( -VG * v + HALF );
	const int b = y + static_cast<int>( UB * u + HALF );

	auto toByte = []( int value ) {
		return static_cast<byte>( idMath::ClampInt( 0, 255, value >> 6 ) );
	};
	return { toByte( r ), toByte( g ), toByte( b ), 0 };
}

/*
==============
idCinematicLocal::ParseCodeBook

What it doesn't have stays from the one before
==============
*/
void idCinematicLocal::ParseCodeBook( int flags ) {
	int num2 = 256;
	int num4 = 256;

	if ( flags ) {
		num2 = flags >> 8;
		num4 = flags & 0xFF;
		if ( !num2 ) {
			num2 = 256;
		}
	}

	codeBook_t &book = codeBook[0];
	reader_t    in = { data.data(), data.data() + data.size() };

	for ( int i = 0; i < num2; i++ ) {
		byte luma[4];
		for ( byte &y : luma ) {
			y = in.Byte();
		}
		const byte u = in.Byte();
		const byte v = in.Byte();

		for ( int j = 0; j < 4; j++ ) {
			book.cells2[i][j] = RoQ_ToRGBA( { luma[j], u, v } );
		}
	}

	for ( int i = 0; i < num4; i++ ) {
		const rgba_t *parts[4];
		for ( const rgba_t *&part : parts ) {
			part = book.cells2[in.Byte()];
		}

		for ( int y = 0; y < 4; y++ ) {
			for ( int x = 0; x < 4; x++ ) {
				book.cells4[i][y * 4 + x] =
					parts[( y & 2 ) + ( x >> 1 )][( y & 1 ) * 2 + ( x & 1 )];
			}
		}
		for ( int y = 0; y < 8; y++ ) {
			for ( int x = 0; x < 8; x++ ) {
				book.cells8[i][y * 8 + x] =
					book.cells4[i][( y >> 1 ) * 4 + ( x >> 1 )];
			}
		}
	}
}

/*
==============
idCinematicLocal::CopyCell
==============
*/
void idCinematicLocal::CopyCell( int start, int size, const rgba_t *cell ) {
	for ( int y = 0; y < size; y++ ) {
		std::copy_n( cell + y * size, size, &image[start + y * width] );
	}
}

/*
==============
idCinematicLocal::CopyMoved

From the last frame. The vector is relative to the mean one of the frame, which
is in the flags
==============
*/
void idCinematicLocal::CopyMoved( int start, int size, int vector, int flags ) {
	const int meanX = static_cast<signed char>( flags >> 8 );
	const int meanY = static_cast<signed char>( flags & 0xFF );

	int x = ( vector >> 4 ) + meanX - 8;
	int y = ( vector & 15 ) + meanY - 8;
	if ( width == height * 4 ) {
		x *= 2;
		y *= 2;
	}

	// the other picture
	const int from = start + ( start < NumPixels() ? 1 : -1 ) * NumPixels()
		- ( y * width + x );
	const int last = from + ( size - 1 ) * width + size;
	if ( from < 0 || last > static_cast<int>( image.size() ) ) {
		return;
	}

	for ( int row = 0; row < size; row++ ) {
		// in a damaged file the two can overlap
		memmove( &image[start + row * width], &image[from + row * width],
			size * sizeof( rgba_t ) );
	}
}

/*
==============
idCinematicLocal::ParseFrame
==============
*/
void idCinematicLocal::ParseFrame( int flags ) {
	if ( numQuads < 0 ) {
		status = FMV_EOF; // it has no size
		return;
	}

	enum code_t {
		CODE_KEEP,
		CODE_MOVE,
		CODE_CELL,
		CODE_SPLIT
	};

	const codeBook_t &book = codeBook[0];
	const int         target = ( numQuads & 1 ) ? NumPixels() : 0;
	reader_t          in = { data.data(), data.data() + data.size() };

	// the codes come in words of eight, high bits first
	int  codes = 0;
	int  numCodes = 0;
	auto nextCode = [&]() {
		if ( numCodes == 0 ) {
			codes = in.Word();
			numCodes = 8;
		}
		numCodes--;
		return static_cast<code_t>( codes >> numCodes * 2 & 3 );
	};

	auto drawBlock4 = [&]( int start ) {
		switch ( nextCode() ) {
			case CODE_KEEP: break;
			case CODE_MOVE: CopyMoved( start, 4, in.Byte(), flags ); break;
			case CODE_CELL: CopyCell( start, 4, book.cells4[in.Byte()] ); break;
			case CODE_SPLIT:
				for ( int part : { 0, 2, width * 2, width * 2 + 2 } ) {
					CopyCell( start + part, 2, book.cells2[in.Byte()] );
				}
				break;
		}
	};

	auto drawBlock8 = [&]( int start ) {
		switch ( nextCode() ) {
			case CODE_KEEP: break;
			case CODE_MOVE: CopyMoved( start, 8, in.Byte(), flags ); break;
			case CODE_CELL: CopyCell( start, 8, book.cells8[in.Byte()] ); break;
			case CODE_SPLIT:
				for ( int part : { 0, 4, width * 4, width * 4 + 4 } ) {
					drawBlock4( start + part );
				}
				break;
		}
	};

	// four blocks of 8x8 after each other are one of 16x16
	for ( int y = 0; y < height; y += 16 ) {
		for ( int x = 0; x < width; x += 16 ) {
			for ( int i = 0; i < 4; i++ ) {
				const int x8 = x + ( i & 1 ) * 8;
				const int y8 = y + ( i >> 1 ) * 8;

				if ( x8 + 8 <= width && y8 + 8 <= height ) {
					drawBlock8( target + y8 * width + x8 );
				}
			}
		}
	}

	shown = &image[target];

	// the second frame is relative to the first one
	if ( numQuads == 0 ) {
		std::copy_n( &image[0], NumPixels(), &image[NumPixels()] );
	}
	numQuads++;
}

/*
==============
idCinematicLocal::RepeatFrame
==============
*/
void idCinematicLocal::RepeatFrame() {
	if ( numQuads < 1 ) {
		return;
	}

	const int target = ( numQuads & 1 ) ? NumPixels() : 0;
	std::copy_n( &image[NumPixels() - target], NumPixels(), &image[target] );

	shown = &image[target];
	numQuads++;
}

/*
==============
idCinematicLocal::ParseJpeg

The first frame can be a picture, upside down
==============
*/
void idCinematicLocal::ParseJpeg() {
	if ( numQuads != 0 ) {
		return;
	}

	int   jpegWidth, jpegHeight, components;
	byte *decoded =
		stbi_load_from_memory( data.data(), static_cast<int>( data.size() ),
			&jpegWidth, &jpegHeight, &components, 4 );

	if ( decoded && jpegWidth == width && jpegHeight == height ) {
		for ( int y = 0; y < height; y++ ) {
			memcpy( &image[( height - 1 - y ) * width], decoded + y * width * 4,
				width * 4 );
		}
	} else {
		common->Warning( "bad jpeg packet in '%s'", iFile->GetName() );
	}
	stbi_image_free( decoded );

	std::copy_n( &image[0], NumPixels(), &image[NumPixels()] );
	numQuads++;
}

//===========================================

/*
==============
idSndWindow::InitFromFile
==============
*/
bool idSndWindow::InitFromFile( const char *qpath, bool looping ) {
	idStr fname = qpath;

	fname.ToLower();
	if ( !fname.Icmp( "waveform" ) ) {
		showWaveform = true;
	} else {
		showWaveform = false;
	}
	return true;
}

/*
==============
idSndWindow::ImageForTime
==============
*/
cinData_t idSndWindow::ImageForTime( int milliseconds ) {
	return soundSystem->ImageForTime( milliseconds, showWaveform );
}

/*
==============
idSndWindow::AnimationLength
==============
*/
int idSndWindow::AnimationLength() {
	return -1;
}
