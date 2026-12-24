#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <iterator>
#include <stdexcept>

/*
==============================================================================

    Messages

    The bytes are the network protocol and the demo format: both sides have
    to agree on every bit.

==============================================================================
*/

/*
================
Bytes

What was written so far, in hex
================
*/
static idStr Bytes( const idBitMsg &msg ) {
	idStr text;

	for ( int i = 0; i < msg.GetSize(); i++ ) {
		text += va( "%02x", msg.GetData()[i] );
	}
	return text;
}

struct testMsg_t {
	byte     buffer[2048];
	idBitMsg msg;

	testMsg_t() { msg.Init( buffer, sizeof( buffer ) ); }
};

TEST( message, BitOrder ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;

	// the low bits first, from the low bits of the byte
	msg.WriteBits( 1, 1 );
	msg.WriteBits( 2, 3 );
	msg.WriteBits( 0x1234, 16 );
	CHECK_EQ( Bytes( msg ), "452301" );
	CHECK_EQ( msg.GetNumBitsWritten(), 20 );

	msg.WriteByteAlign();
	msg.WriteLong( 0x12345678 );
	msg.WriteShort( -2 );
	msg.WriteFloat( 1.0f );
	CHECK_EQ( Bytes( msg ), "45230178563412feff0000803f" );

	msg.BeginReading();
	CHECK_EQ( msg.ReadBits( 4 ), 5 );
	CHECK_EQ( msg.ReadBits( 16 ), 0x1234 );
	msg.ReadByteAlign();
	CHECK_EQ( msg.ReadLong(), 0x12345678 );
	CHECK_EQ( msg.ReadShort(), -2 );
	CHECK_EQ( msg.ReadFloat(), 1.0f );
	CHECK_EQ( msg.GetRemainingReadBits(), 0 );

	// -1 at the end, not an error, if the type can hold it
	CHECK_EQ( msg.ReadByte(), 255 );
	CHECK_EQ( msg.ReadLong(), -1 );
}

TEST( message, ValuesTooBig ) {
	testMsg_t test;
	const int numWarnings = Test_NumWarnings();

	// a warning, and the low bits are sent
	test.msg.WriteBits( 0x123, 8 );
	test.msg.WriteBits( 200, -8 );
	CHECK_EQ( Test_NumWarnings(), numWarnings + 2 );
	CHECK_EQ( Bytes( test.msg ), "23c8" );

	test.msg.BeginReading();
	CHECK_EQ( test.msg.ReadBits( 8 ), 0x23 );
	CHECK_EQ( test.msg.ReadBits( -8 ), -56 );
}

TEST( message, State ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;
	int       size, bit;

	msg.WriteBits( 7, 5 );
	msg.SaveWriteState( size, bit );
	msg.WriteLong( -1 );
	msg.RestoreWriteState( size, bit );
	msg.WriteBits( 0, 3 );
	CHECK_EQ( Bytes( msg ), "07" );

	// an overflow that is allowed starts the message again
	msg.Init( test.buffer, 4 );
	msg.BeginWriting();
	msg.SetAllowOverflow( true );
	msg.WriteLong( 1 );
	msg.WriteByte( 2 );
	CHECK( msg.IsOverflowed() );
	CHECK_EQ( msg.GetSize(), 0 );
}

TEST( message, Strings ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;
	char      buffer[8];

	msg.WriteString( "ab\xe9%" );
	msg.WriteString( "abcdef", 4 );
	msg.WriteString( nullptr );
	msg.WriteString( "\xe9", -1, false );
	msg.WriteString( "a long string" );
	CHECK_EQ( Bytes( msg ).Left( 24 ), "61622e25006162630000e900" );

	msg.BeginReading();

	// a percent sign could be a format string for somebody
	CHECK_EQ( msg.ReadString( buffer, sizeof( buffer ) ), 4 );
	CHECK_EQ( buffer, "ab.." );
	CHECK_EQ( msg.ReadString( buffer, sizeof( buffer ) ), 3 );
	CHECK_EQ( msg.ReadString( buffer, sizeof( buffer ) ), 0 );
	CHECK_EQ( msg.ReadString( buffer, sizeof( buffer ) ), 1 );
	CHECK_EQ( buffer, "\xe9" );

	// cut, but read to the end
	CHECK_EQ( msg.ReadString( buffer, sizeof( buffer ) ), 7 );
	CHECK_EQ( buffer, "a long " );
	CHECK_EQ( msg.GetRemaingData(), 0 );
}

TEST( message, Data ) {
	testMsg_t test;
	netadr_t  address = {};
	byte      data[4] = {};

	address.type = NA_IP;
	address.ip[0] = 127;
	address.ip[3] = 1;
	address.port = 27666;

	test.msg.WriteBits( 1, 1 );
	test.msg.WriteNetadr( address );
	test.msg.WriteData( "xyz", 3 );
	CHECK_EQ( Bytes( test.msg ), "017f000001126c78797a" );

	netadr_t readAddress;
	test.msg.BeginReading();
	test.msg.ReadBits( 1 );
	test.msg.ReadByteAlign();
	test.msg.ReadNetadr( &readAddress );
	CHECK_EQ( readAddress.ip[0], 127 );
	CHECK_EQ( readAddress.port, 27666 );
	CHECK_EQ( test.msg.ReadData( data, 4 ), 3 );
	CHECK_EQ( data[2], 'z' );
}

// angles and floats are cut, not rounded
TEST( message, Quantized ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;

	msg.WriteAngle8( 90.0f );
	msg.WriteAngle8( -1.0f );
	msg.WriteAngle16( 359.99f );
	msg.WriteAngle16( -45.0f );
	msg.WriteFloat( 3.14159f, 5, 10 );
	msg.WriteFloat( -1e10f, 5, 10 );
	msg.WriteFloat( 1e-10f, 5, 10 );
	CHECK_EQ( Bytes( msg ), "4000feff00e04806ffbf0178" );

	msg.BeginReading();
	CHECK_EQ( msg.ReadAngle8(), 90.0f );
	CHECK_EQ( msg.ReadAngle8(), 0.0f );
	msg.ReadAngle16();
	CHECK_EQ( msg.ReadAngle16(), -45.0f );
	CHECK_EQ( msg.ReadFloat( 5, 10 ), 3.140625f );
	CHECK_EQ( msg.ReadFloat( 5, 10 ), -65504.0f );
}

TEST( message, FloatBits ) {
	idTestDigest digest;
	idRandom     random( 1 );

	for ( int i = 0; i < 1000; i++ ) {
		const float value = random.CRandomFloat() * 1000.0f;

		for ( const int exponent : { 4, 5, 8 } ) {
			for ( const int mantissa : { 3, 11, 23 } ) {
				const int bits =
					idMath::FloatToBits( value, exponent, mantissa );
				digest.Add( bits );
				digest.Add( idMath::BitsToFloat( bits, exponent, mantissa ) );
			}
		}
		CHECK_EQ(
			idMath::BitsToFloat( idMath::FloatToBits( value, 8, 23 ), 8, 23 ),
			value );
	}
	CHECK_EQ( digest.Get(), 0x1ffb1793 );
}

TEST( message, Directions ) {
	idTestDigest digest;
	idRandom     random( 2 );

	for ( int i = 0; i < 1000; i++ ) {
		idVec3 dir;
		for ( int j = 0; j < 3; j++ ) {
			dir[j] = random.CRandomFloat();
		}
		dir.Normalize();

		for ( const int numBits : { 9, 24 } ) {
			const int    bits = idBitMsg::DirToBits( dir, numBits );
			const idVec3 back = idBitMsg::BitsToDir( bits, numBits );

			digest.Add( bits );
			digest.Add( back );
			CHECK( back * dir > ( numBits == 9 ? 0.86f : 0.998f ) );
		}
	}
	CHECK_EQ( digest.Get(), 0x813b7ed6 );
}

// one message is used for many, and has to start empty each time
TEST( message, InitStartsAgain ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;

	msg.WriteBits( 1, 3 );
	msg.ReadBits( 2 );
	msg.Init( test.buffer, sizeof( test.buffer ) );
	CHECK_EQ( msg.GetSize(), 0 );
	CHECK_EQ( msg.GetReadBit(), 0 );
	msg.WriteByte( 7 );
	CHECK_EQ( Bytes( msg ), "07" );
}

TEST( message, Limits ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;
	byte      data[8] = {};

	msg.WriteBits( INT_MAX, 31 );
	msg.WriteBits( -( 1 << 30 ), -31 );
	CHECK_EQ( msg.ReadBits( 31 ), INT_MAX );
	CHECK_EQ( msg.ReadBits( -31 ), -( 1 << 30 ) );

	// what is left, not what was asked for
	msg.BeginWriting();
	msg.BeginReading();
	msg.WriteData( "abc", 3 );
	CHECK_EQ( msg.ReadData( data, 8 ), 3 );
	CHECK_EQ( msg.ReadData( data, 8 ), 0 );
	CHECK_EQ( msg.ReadData( data, -1 ), 0 );
}

TEST( message, Delta ) {
	testMsg_t test;
	idBitMsg &msg = test.msg;

	// one bit when nothing changed, else the bit and the whole value
	msg.WriteDeltaLong( 5, 5 );
	msg.WriteDeltaByte( 5, 6 );
	msg.WriteDeltaShort( 1, -1 );
	msg.WriteDeltaFloat( 1.0f, 2.0f );

	// only the bits below the highest one that changed
	msg.WriteDeltaByteCounter( 100, 103 );
	msg.WriteDeltaShortCounter( 1000, 1003 );
	msg.WriteDeltaLongCounter( 70000, 70100 );
	msg.WriteDeltaLongCounter( 9, 9 );
	CHECK_EQ( Bytes( msg ), "1afcff0f000000248b116a00" );

	msg.BeginReading();
	CHECK_EQ( msg.ReadDeltaLong( 5 ), 5 );
	CHECK_EQ( msg.ReadDeltaByte( 5 ), 6 );
	CHECK_EQ( msg.ReadDeltaShort( 1 ), -1 );
	CHECK_EQ( msg.ReadDeltaFloat( 1.0f ), 2.0f );
	CHECK_EQ( msg.ReadDeltaByteCounter( 100 ), 103 );
	CHECK_EQ( msg.ReadDeltaShortCounter( 1000 ), 1003 );
	CHECK_EQ( msg.ReadDeltaLongCounter( 70000 ), 70100 );
	CHECK_EQ( msg.ReadDeltaLongCounter( 9 ), 9 );
}

// each bit alone, and all of them
TEST( message, DeltaCounters ) {
	for ( int bit = 0; bit <= 32; bit++ ) {
		testMsg_t test;
		idBitMsg &msg = test.msg;
		const int oldValue = 0x5a5a5a5a;
		const int newValue = oldValue ^ ( bit < 32 ? 1u << bit : ~0u );

		msg.WriteDeltaByteCounter( oldValue & 0xff, newValue & 0xff );
		msg.WriteDeltaShortCounter( oldValue & 0xffff, newValue & 0xffff );
		msg.WriteDeltaLongCounter( oldValue, newValue );

		msg.BeginReading();
		CHECK_EQ(
			msg.ReadDeltaByteCounter( oldValue & 0xff ), newValue & 0xff );
		CHECK_EQ(
			msg.ReadDeltaShortCounter( oldValue & 0xffff ), newValue & 0xffff );
		CHECK_EQ( msg.ReadDeltaLongCounter( oldValue ), newValue );
	}
}

// a length that no writer sends must not stop the engine
TEST( message, DeltaCounterDamaged ) {
	testMsg_t test;

	test.msg.WriteLong( -1 );
	test.msg.WriteLong( -1 );
	test.msg.BeginReading();
	CHECK_EQ( test.msg.ReadDeltaByteCounter( 5 ), 5 );
	CHECK_EQ( test.msg.ReadDeltaShortCounter( 6 ), 6 );
	CHECK_EQ( test.msg.ReadDeltaLongCounter( 7 ), 7 );
}

TEST( message, DeltaDict ) {
	testMsg_t test;
	idDict    base, dict, read;

	base.Set( "name", "Player" );
	base.Set( "model", "marine" );
	base.Set( "team", "0" );
	dict.Set( "name", "PLAYER" );
	dict.Set( "team", "1" );
	dict.Set( "new", "x" );

	// changed keys, an empty string, removed keys, an empty string
	CHECK( test.msg.WriteDeltaDict( dict, &base ) );
	static const char expected[] = "name\0PLAYER\0team\0001\0new\0x\0\0model\0";
	CHECK_EQ( test.msg.GetSize(), sizeof( expected ) );
	CHECK( memcmp( test.buffer, expected, sizeof( expected ) ) == 0 );
	CHECK( !test.msg.WriteDeltaDict( dict, &dict ) );
	test.msg.WriteDeltaDict( dict, nullptr );

	test.msg.BeginReading();
	CHECK( test.msg.ReadDeltaDict( read, &base ) );
	CHECK_EQ( read.Checksum(), dict.Checksum() );
	CHECK( !test.msg.ReadDeltaDict( read, &dict ) );
	CHECK( test.msg.ReadDeltaDict( read, nullptr ) );
	CHECK_EQ( read.Checksum(), dict.Checksum() );
}

/*
================
WriteState

An entity's state, as the game writes one into a snapshot
================
*/
static void WriteState( idBitMsgDelta &msg, int frame ) {
	idDict dict;

	dict.Set( "skin", frame > 1 ? "red" : "blue" );
	msg.WriteBits( 3, 3 );
	msg.WriteLong( frame );
	msg.WriteFloat( 0.5f );
	msg.WriteDeltaFloat( 0.0f, frame * 1.0f );
	msg.WriteDeltaLong( 7, 7 );
	msg.WriteDir( idVec3( 0.0f, 0.0f, 1.0f ), 24 );
	msg.WriteString( frame > 1 ? "walk" : "idle" );
	msg.WriteData( "data", 4 );
	msg.WriteDict( dict );
	msg.WriteDeltaByteCounter( 20, 20 + frame * 2 );
	msg.WriteDeltaShortCounter( 300, 300 + frame * 2 );
	msg.WriteDeltaLongCounter( 5000, 5000 + frame * 2 );
}

static void ReadState( idBitMsgDelta &msg, int frame ) {
	char   text[16];
	idDict dict;

	CHECK_EQ( msg.ReadBits( 3 ), 3 );
	CHECK_EQ( msg.ReadLong(), frame );
	CHECK_EQ( msg.ReadFloat(), 0.5f );
	CHECK_EQ( msg.ReadDeltaFloat( 0.0f ), frame * 1.0f );
	CHECK_EQ( msg.ReadDeltaLong( 7 ), 7 );
	CHECK( msg.ReadDir( 24 ).Compare( idVec3( 0.0f, 0.0f, 1.0f ), 2e-3f ) );
	msg.ReadString( text, sizeof( text ) );
	CHECK_EQ( text, frame > 1 ? "walk" : "idle" );
	msg.ReadData( text, 4 );
	CHECK( memcmp( text, "data", 4 ) == 0 );
	msg.ReadDict( dict );
	CHECK_EQ( dict.GetString( "skin" ), frame > 1 ? "red" : "blue" );
	CHECK_EQ( msg.ReadDeltaByteCounter( 20 ), 20 + frame * 2 );
	CHECK_EQ( msg.ReadDeltaShortCounter( 300 ), 300 + frame * 2 );
	CHECK_EQ( msg.ReadDeltaLongCounter( 5000 ), 5000 + frame * 2 );
}

// a snapshot against the one before it, and the new base on both sides
TEST( message, SnapshotDelta ) {
	testMsg_t     base, server, client, delta;
	idBitMsgDelta msg;

	msg.Init( nullptr, &base.msg, &delta.msg );
	WriteState( msg, 1 );
	CHECK( msg.HasChanged() );
	delta.msg.BeginReading();
	msg.Init(
		nullptr, &client.msg, const_cast<const idBitMsg *>( &delta.msg ) );
	ReadState( msg, 1 );
	CHECK_EQ( Bytes( client.msg ), Bytes( base.msg ) );

	// the same state again is a zero for each value
	delta.msg.BeginWriting();
	base.msg.BeginReading();
	msg.Init( &base.msg, nullptr, &delta.msg );
	WriteState( msg, 1 );
	CHECK( !msg.HasChanged() );
	CHECK_EQ( Bytes( delta.msg ), "00000000" );

	delta.msg.BeginWriting();
	base.msg.BeginReading();
	msg.Init( &base.msg, &server.msg, &delta.msg );
	WriteState( msg, 2 );
	CHECK( msg.HasChanged() );
	CHECK_EQ( Bytes( delta.msg ),
		"0a000000180000008877616c6b0000736b696e00"
		"72656400000009177820" );

	client.msg.BeginWriting();
	base.msg.BeginReading();
	delta.msg.BeginReading();
	msg.Init(
		&base.msg, &client.msg, const_cast<const idBitMsg *>( &delta.msg ) );
	ReadState( msg, 2 );
	CHECK_EQ( Bytes( client.msg ), Bytes( server.msg ) );
}

/*
==============================================================================

    Hashes

==============================================================================
*/

// RFC 1320 and RFC 1321. The engine folds a digest into one word
TEST( message, PublishedDigests ) {
	static const struct {
		const char  *text;
		unsigned int crc;
		const char  *md4;
		const char  *md5;
	} vectors[] = {
		{ "", 0x00000000, "31d6cfe0d16ae931b73c59d7e0c089c0",
			"d41d8cd98f00b204e9800998ecf8427e" },
		{ "a", 0xe8b7be43, "bde52cb31de33e46245e05fbdbd6fb24",
			"0cc175b9c0f1b6a831c399e269772661" },
		{ "message digest", 0x20159d7f, "d9130a8164549fe818874806e1c7014b",
			"f96b697d7cb7938d525a2f31aaf161d0" },
		{ "abcdefghijklmnopqrstuvwxyz", 0x4c2750bd,
			"d79e1c308aa5bbcdeea8ed63df412da9",
			"c3fcd3d76192e4007dfb496cca67e13b" },
		{ "1234567890123456789012345678901234567890"
		  "1234567890123456789012345678901234567890",
			0x7ca94a72, "e33b4ddc9c38f2199c3e7b164fcc0536",
			"57edf4a22be3c955ac49da2e2107b67a" },
	};
	const auto fold = []( const char *hex ) {
		unsigned int words[4];

		for ( int i = 0; i < 4; i++ ) {
			const idStr word( hex, i * 8, i * 8 + 8 );
			words[i] = BigLong( strtoul( word, nullptr, 16 ) );
		}
		return words[0] ^ words[1] ^ words[2] ^ words[3];
	};

	for ( const auto &vector : vectors ) {
		const int length = strlen( vector.text );

		CHECK_EQ( CRC32_BlockChecksum( vector.text, length ), vector.crc );
		CHECK_EQ(
			MD4_BlockChecksum( vector.text, length ), fold( vector.md4 ) );
		CHECK_EQ(
			MD5_BlockChecksum( vector.text, length ), fold( vector.md5 ) );
	}
}

TEST( message, CrcInPieces ) {
	unsigned int crc;

	CRC32_InitChecksum( crc );
	CRC32_UpdateChecksum( crc, "1234", 4 );
	CRC32_UpdateChecksum( crc, "56789", 5 );
	CRC32_FinishChecksum( crc );
	CHECK_EQ( crc, 0xcbf43926 );
}
