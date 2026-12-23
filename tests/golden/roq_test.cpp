#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"
#include "Golden.h"

/*
==============================================================================

    The roq command: encodes a video of its own, that the player has to show

==============================================================================
*/

struct videoSize_t {
	int width;
	int height;
};

const videoSize_t NORMAL = { 64, 48 };
const videoSize_t WIDE = { 128, 32 }; // the player moves quads twice as far

// the last one is the same image again
const int NUM_IMAGES = 5;

/*
================
DrawFrame

A disc rolls over a gradient, between fields that are hard to encode.
BGR, top down.
================
*/
static idList<byte> DrawFrame( videoSize_t size, int frame ) {
	idList<byte> pixels;

	for ( int y = 0; y < size.height; y++ ) {
		for ( int x = 0; x < size.width; x++ ) {
			const int  dx = x - 10 - 8 * frame;
			const int  dy = y - size.height / 2;
			const bool disc = dx * dx + dy * dy < 7 * 7;
			const bool noise = ( x / 8 + y / 8 ) & 1;

			pixels.Append( disc ? 20 : noise ? 40 + ( x * y & 31 ) : 40 );
			pixels.Append( disc ? 240 : 255 * y / size.height );
			pixels.Append( disc ? 250 : x + frame * 12 );
		}
	}

	return pixels;
}

/*
================
WriteFrames
================
*/
static void WriteFrames( videoSize_t size ) {
	byte header[18] = {};
	header[2] = 2; // not compressed
	header[12] = size.width;
	header[14] = size.height;
	header[16] = 24;
	header[17] = 0x20; // top down

	for ( int i = 0; i < NUM_IMAGES; i++ ) {
		const idList<byte> pixels = DrawFrame( size, i );

		idFile *f = fileSystem->OpenFileWrite( va( "video/test%02d.tga", i ) );
		f->Write( header, sizeof( header ) );
		f->Write( pixels.Ptr(), pixels.Num() );
		fileSystem->CloseFile( f );
	}

	const idStr param = va( "input_dir video\n"
							"filename video/test.roq\n"
							"input\n"
							"test*.tga [00-%02d]\n"
							"test%02d.tga\n"
							"end_input\n",
		NUM_IMAGES - 1, NUM_IMAGES - 1 );
	fileSystem->WriteFile( "video/test.param", param.c_str(), param.Length() );
}

/*
================
EncodeRoQ

Returns the chunks of the file
================
*/
static idStr EncodeRoQ() {
	idGolden::Command( "roq video/test.param\n" );

	byte     *data;
	const int size = fileSystem->ReadFile( "video/test.roq", (void **)&data );
	if ( size < 0 ) {
		return "no file\n";
	}

	idStr text;
	int   chunkSize;

	// the first one has a size of -1
	for ( int at = 8; at + 8 <= size; at += 8 + chunkSize ) {
		const byte *const chunk = data + at;

		chunkSize = chunk[2] | chunk[3] << 8 | chunk[4] << 16;
		if ( at + 8 + chunkSize > size ) {
			text += "cut off\n";
			break;
		}
		text += va( "%02x%02x: %d bytes, flags %02x%02x, checksum %08x\n",
			chunk[1], chunk[0], chunkSize, chunk[7], chunk[6],
			MD4_BlockChecksum( chunk + 8, chunkSize ) );
	}

	fileSystem->FreeFile( data );
	return text;
}

/*
================
RootMeanSquareError
================
*/
static float RootMeanSquareError(
	videoSize_t size, const byte *rgba, int frame ) {
	const idList<byte> bgr = DrawFrame( size, frame );
	const int          numPixels = size.width * size.height;
	float              sum = 0.0f;

	for ( int i = 0; i < numPixels; i++ ) {
		for ( int j = 0; j < 3; j++ ) {
			sum += Square( rgba[i * 4 + j] - bgr[i * 3 + 2 - j] );
		}
	}

	return idMath::Sqrt( sum / ( numPixels * 3 ) );
}

TEST( roq, encode ) {
	WriteFrames( NORMAL );

	const idStr first = EncodeRoQ();
	CHECK_GOLDEN( "roq.txt", first );

	// nothing stays from the first time
	CHECK_SAME_TEXT( EncodeRoQ().c_str(), first.c_str() );
}

TEST( roq, play ) {
	for ( const videoSize_t size : { NORMAL, WIDE } ) {
		WriteFrames( size );
		EncodeRoQ();

		const std::unique_ptr<idCinematic> cinematic( idCinematic::Alloc() );
		CHECK( cinematic->InitFromFile( "video/test.roq", true ) );

		for ( int i = 0; i < NUM_IMAGES; i++ ) {
			const cinData_t cin =
				cinematic->ImageForTime( ( i + 1 ) * 1000 / 30 + 1 );

			CHECK_EQ( cin.imageWidth, size.width );
			CHECK_EQ( cin.imageHeight, size.height );

			const float error = RootMeanSquareError( size, cin.image, i );
			CHECK_NEAR( error, 0.0f, 9.0f );
		}
	}
}
