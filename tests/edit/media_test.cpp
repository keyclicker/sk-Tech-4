// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditMedia.h"
#include "../Test.h"

using namespace std::string_literals;

// little endian
static std::string Number( uint32_t value, int numBytes ) {
	std::string bytes;

	for ( int i = 0; i < numBytes; i++ ) {
		bytes += static_cast<char>( value >> ( 8 * i ) );
	}
	return bytes;
}

TEST( media, images ) {
	std::string tga = "\0\0\2"s + std::string( 9, '\0' ) + Number( 640, 2 )
		+ Number( 480, 2 ) + "\x20\0"s;
	editImageHeader_t header = EditImage_ReadHeader( "a.tga", tga );
	CHECK( header.problem.empty() );
	CHECK_EQ( header.width, 640 );
	CHECK_EQ( header.height, 480 );
	CHECK( header.hasAlpha );

	tga[1] = 1;
	CHECK( !EditImage_ReadHeader( "a.tga", tga ).problem.empty() );

	// a segment, a table, a fill byte, and the frame
	const std::string jpg = "\xFF\xD8\xFF\xE0\0\4xy\xFF\xC4\0\3z\xFF"s
							"\xFF\xC2\0\x11\x08\1\0\2\0\3\1"s;
	header = EditImage_ReadHeader( "a.jpg", jpg );
	CHECK_EQ( header.width, 512 );
	CHECK_EQ( header.height, 256 );
	CHECK_EQ( header.bits, 24 );

	std::string dds( 128, '\0' );
	dds.replace( 0, 4, "DDS " );
	dds.replace( 12, 8, Number( 64, 4 ) + Number( 128, 4 ) );
	dds.replace( 28, 4, Number( 8, 4 ) );
	dds.replace( 80, 8, Number( 4, 4 ) + "DXT5" );
	header = EditImage_ReadHeader( "a.dds", dds );
	CHECK_EQ( header.format.c_str(), "DDS DXT5" );
	CHECK_EQ( header.width, 128 );
	CHECK_EQ( header.numLevels, 8 );
	CHECK( header.hasAlpha );
}

TEST( media, sounds ) {
	const auto wav = []( int channels, int rate ) {
		return "RIFF\0\0\0\0WAVEfmt "s + Number( 16, 4 ) + Number( 1, 2 )
			+ Number( channels, 2 ) + Number( rate, 4 )
			+ Number( rate * channels * 2, 4 ) + Number( channels * 2, 2 )
			+ Number( 16, 2 ) + "data" + Number( rate * channels, 4 )
			+ std::string( rate * channels, '\0' );
	};

	editSoundHeader_t header = EditSound_ReadHeader( "a.wav", wav( 2, 44100 ) );
	CHECK( header.problem.empty() );
	CHECK_EQ( header.numChannels, 2 );
	CHECK_NEAR( header.seconds, 0.5, 1e-9 );

	CHECK( !EditSound_ReadHeader( "a.wav", wav( 1, 48000 ) ).problem.empty() );
	CHECK( !EditSound_ReadHeader( "a.wav", wav( 6, 44100 ) ).problem.empty() );

	const std::string page = "OggS\0\0"s;
	const std::string ogg = page + std::string( 20, '\0' ) + "\1\x1E"
		+ "\1vorbis\0\0\0\0\1"s + Number( 22050, 4 ) + page + Number( 44100, 4 )
		+ Number( 0, 4 );
	header = EditSound_ReadHeader( "a.ogg", ogg );
	CHECK( header.problem.empty() );
	CHECK_EQ( header.numChannels, 1 );
	CHECK_NEAR( header.seconds, 2, 1e-9 );
}

// Files are cut off anywhere, and nothing is read behind their end
TEST( media, damaged ) {
	for ( const char *path : { "a.tga", "a.jpg", "a.dds" } ) {
		for ( const std::string &bytes :
			{ ""s, "\xFF"s, "\xFF\xD8\xFF\xC0"s, "DDS "s } ) {
			CHECK( !EditImage_ReadHeader( path, bytes ).problem.empty() );
		}
	}
	for ( const char *path : { "a.wav", "a.ogg" } ) {
		for ( const std::string &bytes :
			{ ""s, "RIFF"s, "OggS"s, "RIFF\0\0\0\0WAVEfmt \xFF"s } ) {
			CHECK( !EditSound_ReadHeader( path, bytes ).problem.empty() );
		}
	}
}

TEST( media, paths ) {
	CHECK_EQ(
		EditImage_Paths( "a/b/c/d/e/f" )[0].c_str(), "dds/a/b/c/d/e f.dds" );
	CHECK_EQ( EditImage_Paths( "a" )[1].c_str(), "a.tga" );
	CHECK_EQ( EditSound_Paths( "sound/a.wav" )[0].c_str(), "sound/a.ogg" );
}
