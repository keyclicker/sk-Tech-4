// before idlib, which redefines functions of the C library as macros
#include <memory>
#include <string>

#include "../idlib/precompiled.h"

#include "../framework/Unzip.h"
#include "Test.h"

#include <miniz.h>
#include <stb_image.h>
#include <stb_image_write.h>

/*
================
MakeText

Text that compresses, but not to nothing
================
*/
static std::string MakeText( int length ) {
	std::string text;
	idRandom    random( 1 );

	while ( static_cast<int>( text.size() ) < length ) {
		text += va( "word%d ", random.RandomInt( 500 ) );
	}
	text.resize( length );
	return text;
}

/*
================
ReadCurrentFile

Read the open file of a pk4 in small steps, as the engine does
================
*/
static std::string ReadCurrentFile( unzFile pk4 ) {
	std::string text;
	char        buffer[777];
	int         length;

	while (
		( length = unzReadCurrentFile( pk4, buffer, sizeof( buffer ) ) ) > 0 ) {
		text.append( buffer, length );
	}
	CHECK( length == 0 );
	return text;
}

TEST( files, Pk4 ) {
	// in ctest's working directory, the build tree
	static const char path[] = "test.pk4";
	const std::string text = MakeText( 200000 );
	const std::string stored = "stored as it is";

	mz_zip_archive writer = {};
	CHECK( mz_zip_writer_init_file( &writer, path, 0 ) );
	CHECK( mz_zip_writer_add_mem( &writer, "def/deflated.def", text.data(),
		text.size(), MZ_BEST_COMPRESSION ) );
	CHECK( mz_zip_writer_add_mem( &writer, "def/stored.def", stored.data(),
		stored.size(), MZ_NO_COMPRESSION ) );
	CHECK( mz_zip_writer_finalize_archive( &writer ) );
	CHECK( mz_zip_writer_end( &writer ) );

	unzFile pk4 = unzOpen( path );
	CHECK( pk4 != nullptr );
	if ( !pk4 ) {
		return;
	}

	unz_global_info global;
	CHECK( unzGetGlobalInfo( pk4, &global ) == UNZ_OK );
	CHECK( global.number_entry == 2 );

	// the file system builds the pure checksum from this crc
	unz_file_info info;
	char          name[64];
	CHECK( unzGoToFirstFile( pk4 ) == UNZ_OK );
	CHECK( unzGetCurrentFileInfo(
			   pk4, &info, name, sizeof( name ), nullptr, 0, nullptr, 0 )
		== UNZ_OK );
	CHECK( idStr::Cmp( name, "def/deflated.def" ) == 0 );
	CHECK( info.uncompressed_size == text.size() );
	CHECK( info.compressed_size < text.size() );
	CHECK( info.crc == CRC32_BlockChecksum( text.data(), text.size() ) );

	CHECK( unzOpenCurrentFile( pk4 ) == UNZ_OK );
	CHECK( ReadCurrentFile( pk4 ) == text );
	CHECK( unzCloseCurrentFile( pk4 ) == UNZ_OK );

	CHECK( unzGoToNextFile( pk4 ) == UNZ_OK );
	CHECK( unzOpenCurrentFile( pk4 ) == UNZ_OK );
	CHECK( ReadCurrentFile( pk4 ) == stored );
	CHECK( unzCloseCurrentFile( pk4 ) == UNZ_OK );

	CHECK( unzClose( pk4 ) == UNZ_OK );
	remove( path );
}

// saved games and demos go through these
TEST( files, Compressors ) {
	using alloc_t = idCompressor *(*)();
	static const alloc_t allocators[] = {
		idCompressor::AllocNoCompression,
		idCompressor::AllocRunLength_ZeroBased,
		idCompressor::AllocHuffman,
		idCompressor::AllocArithmetic,
		idCompressor::AllocLZSS,
		idCompressor::AllocLZW,
	};
	const std::string text = MakeText( 20000 );

	for ( const alloc_t allocate : allocators ) {
		idFile_Memory file( "compressed" );

		std::unique_ptr<idCompressor> compressor( allocate() );
		compressor->Init( &file, true, 8 );
		compressor->Write( text.data(), text.size() );
		compressor->FinishCompress();

		file.MakeReadOnly();

		std::string                   result( text.size(), '\0' );
		std::unique_ptr<idCompressor> decompressor( allocate() );
		decompressor->Init( &file, false, 8 );
		decompressor->Read( result.data(), result.size() );
		CHECK( result == text );
	}
}

TEST( files, FileValues ) {
	idFile_Memory file( "values" );
	const idVec3  vector( 1.0f, 2.0f, -3.0f );

	file.WriteInt( -5 );
	file.WriteString( "text" );
	file.WriteVec3( vector );
	file.MakeReadOnly();

	int    number;
	idStr  string;
	idVec3 readVector;
	file.ReadInt( number );
	file.ReadString( string );
	file.ReadVec3( readVector );

	CHECK( number == -5 );
	CHECK( string == "text" );
	CHECK( readVector == vector );
}

TEST( files, Jpeg ) {
	constexpr int     width = 32;
	constexpr int     height = 16;
	static const byte color[3] = { 200, 100, 50 };

	byte pixels[width * height * 3];
	for ( int i = 0; i < width * height; i++ ) {
		memcpy( pixels + i * 3, color, 3 );
	}

	std::string jpeg;
	const auto  append = []( void *context, void *data, int size ) {
        static_cast<std::string *>( context )->append(
            static_cast<const char *>( data ), size );
	};
	CHECK(
		stbi_write_jpg_to_func( append, &jpeg, width, height, 3, pixels, 90 ) );

	int   readWidth, readHeight, components;
	byte *read =
		stbi_load_from_memory( reinterpret_cast<const byte *>( jpeg.data() ),
			jpeg.size(), &readWidth, &readHeight, &components, 4 );
	CHECK( read != nullptr );
	if ( !read ) {
		return;
	}

	CHECK( readWidth == width && readHeight == height );
	for ( int i = 0; i < 3; i++ ) {
		CHECK( abs( read[i] - color[i] ) <= 4 );
	}
	CHECK( read[3] == 255 );
	stbi_image_free( read );
}
