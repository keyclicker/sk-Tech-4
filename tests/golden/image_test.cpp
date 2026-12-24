#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"

#include "Golden.h"

#include <string>

/*
==============================================================================

    Image files made here, whole and damaged

    A damaged file is a warning and no image. That no loader reads past the
    end of it is for the sanitizers to see, the tests cut the files off at
    every byte.

==============================================================================
*/

static std::string Bytes( std::initializer_list<int> values ) {
	std::string data;
	for ( int value : values ) {
		data += static_cast<char>( value );
	}
	return data;
}

static std::string Words( std::initializer_list<int> values ) {
	std::string data;
	for ( int value : values ) {
		data += Bytes( { value, value >> 8 } );
	}
	return data;
}

static std::string Longs( std::initializer_list<int> values ) {
	std::string data;
	for ( int value : values ) {
		data += Words( { value, value >> 16 } );
	}
	return data;
}

// The colors of the pixels in hex, a line for a row, or nothing
static idStr LoadPixels( const char *name, const std::string &file ) {
	fileSystem->WriteFile( name, file.data(), static_cast<int>( file.size() ) );

	byte *pic;
	int   width, height;
	R_LoadImage( name, &pic, &width, &height, nullptr, false );

	idStr pixels;
	for ( int i = 0; i < width * height; i++ ) {
		const byte *color = pic + i * 4;
		pixels +=
			va( "%02x%02x%02x%02x", color[0], color[1], color[2], color[3] );
		pixels += ( i + 1 ) % width ? ' ' : '\n';
	}

	if ( pic ) {
		R_StaticFree( pic );
	}
	return pixels;
}

static int CountCutOff( const char *name, const std::string &file ) {
	int count = 0;
	for ( size_t size = 0; size < file.size(); size++ ) {
		count += !LoadPixels( name, file.substr( 0, size ) ).IsEmpty();
	}
	return count;
}

static std::string TgaHeader(
	int type, int width, int height, int bits, int attributes = 0 ) {
	return Bytes( { 0, 0, type, 0, 0, 0, 0, 0, 0, 0, 0, 0 } )
		+ Words( { width, height } ) + Bytes( { bits, attributes } );
}

TEST( image, tga ) {
	const std::string pixels =
		Bytes( { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 } );

	// the last row comes first, and blue before red
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 2, 2, 2, 24 ) + pixels ),
		"090807ff 0c0b0aff\n030201ff 060504ff\n" );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 2, 2, 2, 24, 32 ) + pixels ),
		"030201ff 060504ff\n090807ff 0c0b0aff\n" );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 2, 3, 1, 32 ) + pixels ),
		"03020104 07060508 0b0a090c\n" );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 3, 4, 1, 8 ) + pixels ),
		"010101ff 020202ff 030303ff 040404ff\n" );
}

TEST( image, tgaRuns ) {
	// three of one color over the end of a row, one other, too many at the end
	const std::string file = TgaHeader( 10, 2, 3, 24, 32 )
		+ Bytes( { 0x82, 1, 2, 3, 0x00, 4, 5, 6, 0x87, 7, 8, 9 } );

	CHECK_EQ( LoadPixels( "a.tga", file ),
		"030201ff 030201ff\n030201ff 060504ff\n090807ff 090807ff\n" );
	CHECK_EQ( CountCutOff( "a.tga", file ), 0 );
}

TEST( image, tgaDamaged ) {
	const std::string pixels( 48, 'x' );

	CHECK_EQ( CountCutOff( "a.tga", TgaHeader( 2, 4, 4, 24 ) + pixels ), 0 );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 2, 0, 4, 24 ) + pixels ), "" );
	CHECK_EQ(
		LoadPixels( "a.tga", TgaHeader( 2, 65535, 65535, 32 ) + pixels ), "" );
	CHECK_EQ(
		LoadPixels( "a.tga", TgaHeader( 10, 16384, 16384, 32 ) + pixels ), "" );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 1, 4, 4, 24 ) + pixels ), "" );
	CHECK_EQ( LoadPixels( "a.tga", TgaHeader( 10, 4, 4, 16 ) + pixels ), "" );
}

static std::string Bmp(
	int width, int height, int bits, const std::string &data ) {
	return "BM" + Longs( { 54 + static_cast<int>( data.size() ), 0, 54 } )
		+ Longs( { 40, width, height } ) + Words( { 1, bits } )
		+ Longs( { 0, 0, 0, 0, 0, 0 } ) + data;
}

TEST( image, bmp ) {
	// rows take a multiple of four bytes
	const std::string rows = Bytes( { 1, 2, 3, 0 } ) + Bytes( { 4, 5, 6, 0 } );
	const std::string file = Bmp( 1, 2, 24, rows );

	CHECK_EQ( LoadPixels( "a.bmp", file ), "060504ff\n030201ff\n" );
	CHECK_EQ(
		LoadPixels( "a.bmp", Bmp( 1, -2, 24, rows ) ), "030201ff\n060504ff\n" );
	CHECK_EQ( LoadPixels(
				  "a.bmp", Bmp( 2, 1, 16, Words( { 31 << 10 | 1, 2 << 5 } ) ) ),
		"f80008ff 001000ff\n" );

	std::string palette( 1024, '\0' );
	palette.replace( 255 * 4, 3, Bytes( { 1, 2, 3 } ) );
	CHECK_EQ( LoadPixels( "a.bmp",
				  Bmp( 2, 1, 8, palette + Bytes( { 255, 0, 0, 0 } ) ) ),
		"030201ff 000000ff\n" );

	CHECK_EQ( CountCutOff( "a.bmp", file ), 0 );
	CHECK_EQ( LoadPixels( "a.bmp", Bmp( 1, 3, 24, rows ) ), "" );
	CHECK_EQ( LoadPixels( "a.bmp", Bmp( -1, 1, 24, rows ) ), "" );
	CHECK_EQ( LoadPixels( "a.bmp", Bmp( 1, INT_MIN, 24, rows ) ), "" );
	CHECK_EQ( LoadPixels( "a.bmp", Bmp( 1, 1, 4, rows ) ), "" );
}

TEST( image, pcx ) {
	std::string palette( 768, '\0' );
	palette.replace( 5 * 3, 3, Bytes( { 1, 2, 3 } ) );

	const std::string header = Bytes( { 10, 5, 1, 8 } )
		+ Words( { 0, 0, 2, 1, 0, 0 } ) + std::string( 50, '\0' )
		+ Words( { 4 } ) + std::string( 60, '\0' );

	// a run, and rows of three pixels in four bytes
	const std::string file =
		header + Bytes( { 0xC3, 5, 0, 5, 0, 5, 0 } ) + palette;

	CHECK_EQ( LoadPixels( "a.pcx", file ),
		"010203ff 010203ff 010203ff\n010203ff 000000ff 010203ff\n" );

	// the palette is at the end, so a file without its last bytes has another
	CHECK_EQ( CountCutOff( "a.pcx", file ), 0 );
	CHECK_EQ( LoadPixels( "a.pcx", header + palette ), "" );
}

TEST( image, jpgDamaged ) {
	CHECK_EQ( LoadPixels( "a.jpg", "" ), "" );
	CHECK_EQ( LoadPixels( "a.jpg", Bytes( { 0xFF, 0xD8, 0xFF, 0xE0 } ) ), "" );
}

static void WriteSquare( const char *name, int size ) {
	const std::string file =
		TgaHeader( 2, size, size, 24 ) + std::string( size * size * 3, 'x' );
	fileSystem->WriteFile( name, file.data(), static_cast<int>( file.size() ) );
}

TEST( image, cube ) {
	const char *sides[6] = { "px", "nx", "py", "ny", "pz", "nz" };
	for ( const char *side : sides ) {
		WriteSquare( va( "cube_%s.tga", side ), 4 );
	}

	byte     *pics[6];
	int       size;
	ID_TIME_T time;
	CHECK( R_LoadCubeImages( "cube", CF_NATIVE, pics, &size, &time ) );
	CHECK_EQ( size, 4 );
	for ( byte *pic : pics ) {
		CHECK( pic != nullptr );
		R_StaticFree( pic );
	}

	// one is larger: the ones before it are freed, and not given out
	WriteSquare( "cube_pz.tga", 8 );
	CHECK( !R_LoadCubeImages( "cube", CF_NATIVE, pics, &size, &time ) );
	for ( byte *pic : pics ) {
		CHECK( pic == nullptr );
	}

	const idImage *image = globalImages->ImageFromFile(
		"cube", TF_DEFAULT, false, TR_CLAMP, TD_HIGH_QUALITY, CF_NATIVE );
	CHECK( image->defaulted );
}

// The parts of an image program that can't be loaded
TEST( image, programs ) {
	WriteSquare( "good.tga", 4 );
	fileSystem->WriteFile( "bad.tga", "x", 1 );

	auto loads = []( const char *program ) {
		byte     *pic = nullptr;
		int       width, height;
		ID_TIME_T time;
		R_LoadImageProgram( program, &pic, &width, &height, &time );

		if ( !pic ) {
			return false;
		}
		R_StaticFree( pic );
		return true;
	};

	CHECK( loads( "heightmap( add( good, good ), 4 )" ) );
	CHECK( loads( "addnormals( good, scale( good, 1, 2, 3, 4 ) )" ) );

	for ( const char *program : {
			  "bad",
			  "missing",
			  "heightmap( bad, 4 )",
			  "addnormals( good, bad )",
			  "addnormals( bad, good )",
			  "add( good, heightmap( bad, 1 ) )",
			  "smoothnormals( bad )",
			  "scale( bad, 1, 2, 3, 4 )",
			  "invertAlpha( bad )",
			  "invertColor( missing )",
			  "makeIntensity( bad )",
			  "makeAlpha( bad )",
		  } ) {
		CHECK( !loads( program ) );
	}
}

// Names are up to 255 characters, with more around them for the file
TEST( image, precompressedNames ) {
	idImage image;

	image.imgName = "textures/a.b/c(d, e)/f/g/h";
	CHECK_EQ(
		image.PrecompressedFileName(), "dds/textures/a_b/c/d e/f g h.dds" );

	std::string name( 255, 'x' );
	image.imgName = name.c_str();
	CHECK_EQ( image.PrecompressedFileName().Length(), 263 );
}
