// before idlib, which redefines functions of the C library as macros
#include <iterator>
#include <stdexcept>

#include "../idlib/precompiled.h"

#include "Test.h"

/*
==============================================================================

    Memory

==============================================================================
*/

TEST( heap, Alignment ) {
	// one size for each of the small, medium and large heaps
	for ( const int size : { 1, 24, 200, 5000, 100000 } ) {
		void *p = Mem_Alloc( size );
		void *p16 = Mem_Alloc16( size );

		CHECK( reinterpret_cast<uintptr_t>( p ) % sizeof( void * ) == 0 );
		CHECK( reinterpret_cast<uintptr_t>( p16 ) % 16 == 0 );

		memset( p, 0xAA, size );
		memset( p16, 0x55, size );

		Mem_Free( p );
		Mem_Free16( p16 );
	}
}

TEST( heap, KeepsContentsWhenReused ) {
	idList<int *> blocks;

	// free every other block, so the next ones land in the holes
	for ( int i = 0; i < 2000; i++ ) {
		int *block = static_cast<int *>( Mem_Alloc( 8 + i % 700 ) );
		*block = i;
		blocks.Append( block );
	}
	for ( int i = 0; i < blocks.Num(); i += 2 ) {
		Mem_Free( blocks[i] );
		blocks[i] = static_cast<int *>( Mem_Alloc( 16 + i % 300 ) );
		*blocks[i] = i;
	}

	for ( int i = 0; i < blocks.Num(); i++ ) {
		CHECK( *blocks[i] == i );
		Mem_Free( blocks[i] );
	}
}

/*
==============================================================================

    Strings and containers

==============================================================================
*/

TEST( containers, Str ) {
	idStr path = "textures/base_wall/lfwall13.tga";

	CHECK( idStr::Icmp( "DOOM", "doom" ) == 0 );
	CHECK( idStr::FindText( path, "base_wall" ) == 9 );
	CHECK( path.CheckExtension( ".TGA" ) );

	path.StripFileExtension();
	CHECK( path == "textures/base_wall/lfwall13" );

	path.StripPath();
	CHECK( path == "lfwall13" );

	// longer than the buffer inside idStr
	idStr longText;
	for ( int i = 0; i < 100; i++ ) {
		longText += "0123456789";
	}
	CHECK( longText.Length() == 1000 );
	CHECK( longText.Right( 3 ) == "789" );
}

TEST( containers, Dict ) {
	idDict dict;

	dict.Set( "classname", "monster_zombie_fat" );
	dict.SetInt( "health", 100 );
	dict.SetVector( "origin", idVec3( 1.0f, -2.5f, 3.0f ) );
	dict.Set( "CLASSNAME", "light" );

	CHECK( dict.GetNumKeyVals() == 3 );
	CHECK( idStr::Cmp( dict.GetString( "classname" ), "light" ) == 0 );
	CHECK( dict.GetInt( "health" ) == 100 );
	CHECK( dict.GetInt( "missing", "7" ) == 7 );
	CHECK( dict.GetVector( "origin" ) == idVec3( 1.0f, -2.5f, 3.0f ) );

	const idDict copy = dict;
	CHECK( copy.Checksum() == dict.Checksum() );

	dict.Delete( "health" );
	CHECK( dict.FindKey( "health" ) == nullptr );
	CHECK( copy.FindKey( "health" ) != nullptr );
}

TEST( containers, HashIndex ) {
	idHashIndex hash;
	idStrList   names;

	for ( int i = 0; i < 3000; i++ ) {
		const int index = names.Append( va( "name%d", i ) );
		hash.Add( hash.GenerateKey( names[index] ), index );
	}

	for ( int i = 0; i < names.Num(); i += 97 ) {
		int found = hash.First( hash.GenerateKey( names[i] ) );
		while ( found != -1 && names[found] != names[i] ) {
			found = hash.Next( found );
		}
		CHECK( found == i );
	}
}

/*
==============================================================================

    Parsers

==============================================================================
*/

TEST( parser, Lexer ) {
	static const char text[] =
		"// comment\n"
		"material \"with space\" { value -12 0x1F 1.5e2 }";

	idLexer lexer( text, strlen( text ), "lexer" );
	idToken token;

	CHECK( lexer.ExpectTokenString( "material" ) );
	CHECK( lexer.ReadToken( &token ) && token == "with space" );
	CHECK( token.type == TT_STRING && token.line == 2 );
	CHECK( lexer.ExpectTokenString( "{" ) );
	CHECK( lexer.ExpectTokenString( "value" ) );
	CHECK( lexer.ParseInt() == -12 );
	CHECK( lexer.ReadToken( &token ) && token.GetIntValue() == 31 );
	CHECK( lexer.ParseFloat() == 150.0f );
	CHECK( lexer.ExpectTokenString( "}" ) );
	CHECK( !lexer.ReadToken( &token ) );
}

TEST( parser, Preprocessor ) {
	static const char text[] = "#define SIZE 4\n"
							   "#define DOUBLE( x ) ( x + x )\n"
							   "#if SIZE > 3 && !defined( OTHER )\n"
							   "$evalint( DOUBLE( SIZE ) * 2 )\n"
							   "#else\n"
							   "wrong\n"
							   "#endif\n";

	idParser parser( text, strlen( text ), "parser" );
	idToken  token;

	CHECK( parser.ParseInt() == 16 );
	CHECK( !parser.ReadToken( &token ) );
}

/*
==============================================================================

    Messages and checksums

==============================================================================
*/

TEST( message, BitMsg ) {
	byte     buffer[256];
	idBitMsg msg;

	msg.Init( buffer, sizeof( buffer ) );
	msg.WriteBits( 5, 3 );
	msg.WriteBits( -3, -4 );
	msg.WriteLong( -123456789 );
	msg.WriteFloat( 3.25f );
	msg.WriteString( "hello" );
	msg.WriteDeltaLong( 1000, 1001 );

	msg.BeginReading();
	CHECK( msg.ReadBits( 3 ) == 5 );
	CHECK( msg.ReadBits( -4 ) == -3 );
	CHECK( msg.ReadLong() == -123456789 );
	CHECK( msg.ReadFloat() == 3.25f );

	char string[16];
	msg.ReadString( string, sizeof( string ) );
	CHECK( idStr::Cmp( string, "hello" ) == 0 );
	CHECK( msg.ReadDeltaLong( 1000 ) == 1001 );
}

TEST( message, OverflowIsAnError ) {
	byte     buffer[4];
	idBitMsg msg;
	bool     thrown = false;

	msg.Init( buffer, sizeof( buffer ) );
	try {
		msg.WriteLong( 1 );
		msg.WriteLong( 2 );
	} catch ( const std::runtime_error & ) {
		thrown = true;
	}
	CHECK( thrown );
}

/*
================
FoldDigest

The engine's checksums are the four words of a digest xored together
================
*/
static unsigned int FoldDigest( const byte ( &digest )[16] ) {
	unsigned int words[4];

	memcpy( words, digest, sizeof( words ) );
	return words[0] ^ words[1] ^ words[2] ^ words[3];
}

// the pure server checksums are made of these, they have to stay the same
TEST( message, Checksums ) {
	// clang-format off
	static const byte md4[16] = {
		0xa4, 0x48, 0x01, 0x7a, 0xaf, 0x21, 0xd8, 0x52,
		0x5f, 0xc1, 0x0a, 0xe8, 0x7a, 0xa6, 0x72, 0x9d
	};
	static const byte md5[16] = {
		0x90, 0x01, 0x50, 0x98, 0x3c, 0xd2, 0x4f, 0xb0,
		0xd6, 0x96, 0x3f, 0x7d, 0x28, 0xe1, 0x7f, 0x72
	};
	// clang-format on

	CHECK( CRC32_BlockChecksum( "123456789", 9 ) == 0xcbf43926 );
	CHECK( MD4_BlockChecksum( "abc", 3 ) == FoldDigest( md4 ) );
	CHECK( MD5_BlockChecksum( "abc", 3 ) == FoldDigest( md5 ) );
}

/*
==============================================================================

    Math

==============================================================================
*/

TEST( math, InvSqrt ) {
	for ( const float x : { 0.001f, 1.0f, 2.0f, 100.0f, 1e6f } ) {
		const float expected = 1.0f / sqrtf( x );

		CHECK( idMath::Fabs( idMath::InvSqrt( x ) - expected )
			<= expected * 1e-5f );
	}
}

TEST( math, Rotations ) {
	const idAngles angles( 20.0f, -130.0f, 45.0f );
	const idMat3   axis = angles.ToMat3();

	CHECK( ( axis * axis.Transpose() ).Compare( mat3_identity, 1e-5f ) );
	CHECK( axis.ToQuat().ToMat3().Compare( axis, 1e-5f ) );
	CHECK( axis.ToAngles().Compare( angles, 1e-2f ) );

	const idVec3 forward = idAngles( 0.0f, 90.0f, 0.0f ).ToForward();
	CHECK( forward.Compare( idVec3( 0.0f, 1.0f, 0.0f ), 1e-5f ) );
}

TEST( math, MatXInverse ) {
	idMatX m, inverse, identity;

	m.Random( 6, 6, 1 );
	inverse = m;
	CHECK( inverse.InverseSelf() );

	identity.Identity( 6, 6 );
	CHECK( ( m * inverse ).Compare( identity, 1e-2f ) );
}

TEST( math, WindingClip ) {
	idFixedWinding winding;

	winding.BaseForPlane( idPlane( 0.0f, 0.0f, 1.0f, 0.0f ) );
	CHECK( winding.GetNumPoints() == 4 );

	const idPlane edges[] = {
		{ 1.0f, 0.0f, 0.0f, 8.0f },
		{ -1.0f, 0.0f, 0.0f, 8.0f },
		{ 0.0f, 1.0f, 0.0f, 8.0f },
		{ 0.0f, -1.0f, 0.0f, 8.0f },
	};
	for ( const idPlane &edge : edges ) {
		CHECK( winding.ClipInPlace( edge ) );
	}
	CHECK( idMath::Fabs( winding.GetArea() - 256.0f ) < 0.1f );
}

// the generic SIMD code is unrolled by hand, compare it with the plain loop
TEST( math, SimdDot ) {
	float a[67], b[67];
	float expected = 0.0f;

	for ( int i = 0; i < static_cast<int>( std::size( a ) ); i++ ) {
		a[i] = static_cast<float>( i - 30 );
		b[i] = static_cast<float>( 5 - i % 11 );
	}

	for ( int count = 0; count < static_cast<int>( std::size( a ) ); count++ ) {
		float dot;

		SIMDProcessor->Dot( dot, a, b, count );
		CHECK( dot == expected );

		expected += a[count] * b[count];
	}
}
