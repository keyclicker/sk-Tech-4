// before idlib, which redefines functions of the C library as macros
#include <climits>
#include <memory>
#include <random>
#include <string>
#include <utility>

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
ReadStream

Read a file of a pk4 in small steps, as the engine does
================
*/
static std::string ReadStream( idZipStream &stream ) {
	std::string text;
	char        buffer[777];
	int         length;

	while ( ( length = stream.Read( buffer, sizeof( buffer ) ) ) > 0 ) {
		text.append( buffer, length );
	}
	CHECK( stream.Tell() == static_cast<int>( text.size() ) );
	return text;
}

/*
================
idTestPk4

A pk4 in ctest's working directory, the build tree
================
*/
class idTestPk4 {
public:
	static constexpr char PATH[] = "test.pk4";

	idTestPk4();
	~idTestPk4() { remove( PATH ); }

	// what is on disk, and something else in its place
	static std::string Read();
	static void Write( const std::string &data );

	const std::string deflated = MakeText( 200000 );
	const std::string stored = "stored as it is";
};

idTestPk4::idTestPk4() {
	mz_zip_archive writer = {};

	CHECK( mz_zip_writer_init_file( &writer, PATH, 0 ) );
	CHECK( mz_zip_writer_add_mem( &writer, "def/deflated.def", deflated.data(),
		deflated.size(), MZ_BEST_COMPRESSION ) );
	CHECK( mz_zip_writer_add_mem( &writer, "def/stored.def", stored.data(),
		stored.size(), MZ_NO_COMPRESSION ) );
	CHECK( mz_zip_writer_finalize_archive( &writer ) );
	CHECK( mz_zip_writer_end( &writer ) );
}

std::string idTestPk4::Read() {
	std::string data;
	FILE       *file = fopen( PATH, "rb" );
	int         c;

	while ( ( c = fgetc( file ) ) != EOF ) {
		data += static_cast<char>( c );
	}
	fclose( file );
	return data;
}

void idTestPk4::Write( const std::string &data ) {
	FILE *file = fopen( PATH, "wb" );

	fwrite( data.data(), 1, data.size(), file );
	fclose( file );
}

TEST( files, Pk4 ) {
	const idTestPk4 pk4;

	const auto entries = ReadZipDirectory( idTestPk4::PATH );
	CHECK( entries && entries->size() == 2 );
	if ( !entries || entries->size() != 2 ) {
		return;
	}

	// the file system builds the pure checksum from this crc
	const zipEntry_t &deflated = entries->front();
	CHECK( deflated.name == "def/deflated.def" );
	CHECK( deflated.size == pk4.deflated.size() );
	CHECK( deflated.compressedSize < pk4.deflated.size() );
	CHECK( deflated.crc
		== CRC32_BlockChecksum( pk4.deflated.data(), pk4.deflated.size() ) );

	auto stream = idZipStream::Open( idTestPk4::PATH, deflated );
	CHECK( stream && ReadStream( *stream ) == pk4.deflated );
	if ( stream ) {
		stream->Rewind();
		CHECK( ReadStream( *stream ) == pk4.deflated );
	}

	stream = idZipStream::Open( idTestPk4::PATH, entries->back() );
	CHECK( stream && ReadStream( *stream ) == pk4.stored );
}

// a program in front of the zip moves everything
TEST( files, Pk4AfterProgram ) {
	const idTestPk4 pk4;

	idTestPk4::Write( std::string( 1000, 'x' ) + idTestPk4::Read() );

	const auto entries = ReadZipDirectory( idTestPk4::PATH );
	CHECK( entries && entries->size() == 2 );
	if ( entries && entries->size() == 2 ) {
		const auto stream =
			idZipStream::Open( idTestPk4::PATH, entries->front() );
		CHECK( stream && ReadStream( *stream ) == pk4.deflated );
	}
}

// Whatever is wrong with a pk4, reading it has to end, and in bounds. The
// sanitizers look for the rest
TEST( files, Pk4Damaged ) {
	const idTestPk4   pk4;
	const std::string whole = idTestPk4::Read();
	idRandom          random( 1 );

	const auto readAll = [] {
		const auto entries = ReadZipDirectory( idTestPk4::PATH );
		if ( !entries ) {
			return;
		}
		for ( const zipEntry_t &entry : *entries ) {
			const auto stream = idZipStream::Open( idTestPk4::PATH, entry );
			if ( stream ) {
				ReadStream( *stream );
			}
		}
	};

	for ( int i = 0; i < 40; i++ ) {
		idTestPk4::Write( whole.substr( random.RandomInt( whole.size() ) ) );
		readAll();
		idTestPk4::Write( whole.substr( 0, random.RandomInt( whole.size() ) ) );
		readAll();
	}

	// the directory is at the end
	for ( int i = 0; i < 300; i++ ) {
		std::string damaged = whole;
		for ( int j = 0; j < 3; j++ ) {
			damaged[damaged.size() - 1 - random.RandomInt( 200 )] =
				static_cast<char>( random.RandomInt( 256 ) );
		}
		idTestPk4::Write( damaged );
		readAll();
	}
}

TEST( files, SeekInPk4 ) {
	const idTestPk4 pk4;
	const auto      entries = ReadZipDirectory( idTestPk4::PATH );
	CHECK( entries.has_value() );
	if ( !entries ) {
		return;
	}

	const int    size = static_cast<int>( pk4.deflated.size() );
	idFile_InZip file( "deflated.def", "deflated.def", size,
		idZipStream::Open( idTestPk4::PATH, entries->front() ) );

	const auto charAt = [&]( int pos ) {
		char c = '\0';
		CHECK( file.Tell() == pos );
		CHECK( file.Read( &c, 1 ) == 1 );
		return c == pk4.deflated[pos];
	};

	CHECK( file.Seek( 150000, FS_SEEK_SET ) == 0 && charAt( 150000 ) );
	CHECK( file.Seek( 10, FS_SEEK_CUR ) == 0 && charAt( 150011 ) );
	CHECK( file.Seek( -100000, FS_SEEK_CUR ) == 0 && charAt( 50012 ) );
	CHECK( file.Seek( 1, FS_SEEK_END ) == 0 && charAt( size - 1 ) );
	CHECK( file.Seek( 0, FS_SEEK_SET ) == 0 && charAt( 0 ) );
	CHECK( file.Seek( 1, FS_SEEK_SET ) == 0 && charAt( 1 ) );
	CHECK( file.Seek( size + 1, FS_SEEK_SET ) == -1 );
	CHECK( file.Seek( -1, FS_SEEK_SET ) == -1 && file.Tell() == 0 );
}

TEST( files, MemoryFile ) {
	idFile_Memory file( "memory" );
	char          text[16] = "";

	// writing in the middle doesn't make it longer
	file.Write( "0123456789", 10 );
	CHECK( file.Seek( 2, FS_SEEK_SET ) == 0 );
	file.Write( "ab", 2 );
	CHECK( file.Length() == 10 && file.Tell() == 4 );
	CHECK( file.Seek( 100, FS_SEEK_CUR ) == -1 && file.Tell() == 10 );

	file.MakeReadOnly();
	CHECK( file.Read( text, sizeof( text ) ) == 10 );
	CHECK( idStr::Cmp( text, "01ab456789" ) == 0 );
	CHECK( file.Read( text, sizeof( text ) ) == 0 );
}

// a length that the file made up
TEST( files, DamagedString ) {
	idFile_Memory file( "damaged" );
	idStr         text;

	file.WriteInt( INT_MAX );
	file.Write( "text", 4 );
	file.MakeReadOnly();
	CHECK( file.ReadString( text ) == 4 );
	CHECK( text == "text" );

	// after the end there are only zeros
	int number = 5;
	CHECK( file.ReadInt( number ) == 0 && number == 0 );
}

TEST( files, FloatString ) {
	const auto write = []( const char *format, auto... values ) {
		idFile_Memory file( "text" );
		file.WriteFloatString( format, values... );
		return idStr( file.GetDataPtr() );
	};

	CHECK( write( "%f %f", 0.5, 3.0 ) == "0.5 3" );
	CHECK(
		write( "%.2f|%5d|%x|%c", 0.125, 42, 255, 'c' ) == "0.12|   42|ff|c" );

	const std::string text = MakeText( 20000 );
	CHECK( write( "%s", text.c_str() ) == text.c_str() );
}

// saved games and demos go through these
TEST( files, Compressors ) {
	using alloc_t = idCompressor *(*)();
	static const alloc_t allocators[] = {
		idCompressor::AllocNoCompression,
		idCompressor::AllocRunLength_ZeroBased,
		idCompressor::AllocHuffman,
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

// a demo comes from anywhere
TEST( files, DamagedCompression ) {
	std::mt19937 random( 1 );
	std::string  noise( 100000, '\0' );
	for ( char &c : noise ) {
		c = random();
	}

	for ( const auto allocate :
		{ idCompressor::AllocRunLength_ZeroBased, idCompressor::AllocHuffman,
			idCompressor::AllocLZSS, idCompressor::AllocLZW } ) {
		idFile_Memory file( "noise", std::as_const( noise ).data(),
			static_cast<int>( noise.size() ) );
		std::string   result( 200000, '\0' );

		std::unique_ptr<idCompressor> decompressor( allocate() );
		decompressor->Init( &file, false, 8 );
		const int size = decompressor->Read( result.data(), result.size() );
		CHECK( size >= 0 );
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
