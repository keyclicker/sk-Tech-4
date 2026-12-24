#include "../../idlib/precompiled.h"

#include "../../renderer/tr_local.h"

#include "Golden.h"

#include <memory>
#include <string>

/*
==============================================================================

    The player of RoQ videos, with videos made here

==============================================================================
*/

static constexpr int SIZE = 16;

static std::string Word( int value ) {
	return { static_cast<char>( value ), static_cast<char>( value >> 8 ) };
}

static std::string Bytes( std::initializer_list<int> values ) {
	std::string data;
	for ( int value : values ) {
		data += static_cast<char>( value );
	}
	return data;
}

static std::string Chunk( int type, const std::string &data, int flags = 0 ) {
	const int size = static_cast<int>( data.size() );
	return Word( type ) + Word( size ) + Word( size >> 16 ) + Word( flags )
		+ data;
}

static std::string FileHeader() {
	return Chunk( 0x1084, "", 30 ); // the flags are the frames per second
}

static std::string QuadInfo( int width, int height ) {
	return Chunk(
		0x1001, Word( width ) + Word( height ) + Word( 8 ) + Word( 4 ) );
}

// Cells of 2x2 and of 4x4 pixels, 0 is white and 1 is black
static std::string CodeBook() {
	return Chunk( 0x1002,
		Bytes( { 255, 255, 255, 255, 128, 128, 0, 0, 0, 0, 128, 128 } )
			+ Bytes( { 0, 0, 0, 0, 1, 1, 1, 1 } ),
		0x0202 );
}

// The codes of a frame are two bits: keep, move, cell and split
static std::string Frame(
	int codes, std::initializer_list<int> arguments, int flags = 0 ) {
	return Chunk( 0x1011, Word( codes ) + Bytes( arguments ), flags );
}

static std::string RepeatedFrame() {
	return Chunk( 0x1013, "" );
}

static std::string Video() {
	return FileHeader() + QuadInfo( SIZE, SIZE )
		+ CodeBook()
		// all cells, one split down to 2x2 pixels
		+ Frame( 0b10'10'11'10'10'10'11'10, { 0, 1, 0, 1, 1, 0, 1, 1, 0, 1 } )
		// the second block is the first one moved by 8 pixels to the right
		+ Frame( 0b00'01'00'10 << 8, { 0xF8, 0 }, 0x0100 ) + RepeatedFrame()
		+ Frame( 0b10 << 14, { 1 } );
}

static std::unique_ptr<idCinematic> Play(
	const std::string &file, bool looping ) {
	fileSystem->WriteFile(
		"video/test.roq", file.data(), static_cast<int>( file.size() ) );

	std::unique_ptr<idCinematic> video( idCinematic::Alloc() );
	if ( !video->InitFromFile( "test.roq", looping ) ) {
		return nullptr;
	}

	// from the first time that is asked for, not from that of a view
	backEnd.viewDef = nullptr;
	video->ResetTime( 0 );
	video->ImageForTime( 0 );
	return video;
}

// A character for 2x2 pixels, a line for a row
static idStr Picture( idCinematic &video, int milliseconds ) {
	const cinData_t data = video.ImageForTime( milliseconds );
	CHECK( data.image != nullptr );
	CHECK_EQ( data.imageWidth, SIZE );
	CHECK_EQ( data.imageHeight, SIZE );

	std::string picture;
	for ( int y = 0; y < SIZE; y += 2 ) {
		for ( int x = 0; x < SIZE; x += 2 ) {
			picture += data.image[( y * SIZE + x ) * 4] == 255 ? 'W' : '.';
		}
		picture += '\n';
	}
	return picture.c_str();
}

static const char *const FRAME_1 = "WWWW....\nWWWW....\nWWWW....\nWWWW....\n"
								   "WW......\nWW......\n..W.....\n...W....\n";
static const char *const FRAME_2 = "WWWWWWWW\nWWWWWWWW\nWWWWWWWW\nWWWWWWWW\n"
								   "WW..WWWW\nWW..WWWW\n..W.WWWW\n...WWWWW\n";
static const char *const FRAME_4 = "....WWWW\n....WWWW\n....WWWW\n....WWWW\n"
								   "WW..WWWW\nWW..WWWW\n..W.WWWW\n...WWWWW\n";

TEST( cinematic, frames ) {
	const auto video = Play( Video(), false );
	CHECK( video != nullptr );

	CHECK_EQ( Picture( *video, 34 ), FRAME_1 );
	CHECK_EQ( Picture( *video, 67 ), FRAME_2 );
	CHECK_EQ( Picture( *video, 101 ), FRAME_2 );
	CHECK_EQ( Picture( *video, 134 ), FRAME_4 );

	// that was the last one
	CHECK( video->ImageForTime( 167 ).image == nullptr );
}

TEST( cinematic, looping ) {
	const auto video = Play( Video(), true );
	CHECK( video != nullptr );

	CHECK_EQ( Picture( *video, 134 ), FRAME_4 );

	// starts over at the time of the last frame
	CHECK_EQ( Picture( *video, 168 ), FRAME_1 );
	CHECK_EQ( Picture( *video, 201 ), FRAME_2 );
}

// That nothing is read or written outside is for the sanitizers to see
static void PlayDamaged( const std::string &file ) {
	for ( bool looping : { false, true } ) {
		if ( const auto video = Play( file, looping ) ) {
			for ( int time = 0; time < 400; time += 33 ) {
				video->ImageForTime( time );
			}
		}
	}
}

TEST( cinematic, damaged ) {
	const std::string start = FileHeader() + QuadInfo( SIZE, SIZE );
	const std::string whole = Video();

	for ( size_t size = 0; size < whole.size(); size++ ) {
		PlayDamaged( whole.substr( 0, size ) );
	}

	// no size, bad sizes, one that isn't whole blocks
	PlayDamaged( FileHeader() + CodeBook() + Frame( 0, {} ) );
	PlayDamaged( FileHeader() + QuadInfo( 0, SIZE ) + Frame( 0, {} ) );
	PlayDamaged( FileHeader() + QuadInfo( 65535, 65535 ) + Frame( 0, {} ) );
	PlayDamaged( FileHeader() + QuadInfo( 20, 9 ) + CodeBook()
		+ Frame( 0xAAAA, { 0, 0, 0, 0 } ) );

	// moved from far outside, to all sides
	for ( int flags : { 0x7F7F, 0x8080, 0x7F80, 0x807F } ) {
		PlayDamaged( start + CodeBook() + Frame( 0x5555, { 0, 0, 0, 0 }, flags )
			+ Frame( 0x5555, { 255, 255, 255, 255 }, flags ) );
	}

	// a frame and a code book with less in them than they say, no code book,
	// an unknown chunk, a picture that isn't one
	PlayDamaged( start + CodeBook() + Frame( 0xFFFF, { 1 } ) );
	PlayDamaged( start + Chunk( 0x1002, "abc" ) + Frame( 0xAAAA, { 9 } ) );
	PlayDamaged( start + Frame( 0xAAAA, { 1, 2, 3, 4 } ) );
	PlayDamaged( start + Chunk( 0x4242, "abc" ) + Frame( 0, {} ) );
	PlayDamaged( start + Chunk( 0x1012, "abc" ) + Frame( 0, {} ) );
}
