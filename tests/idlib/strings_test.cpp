#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <cstdint>

/*
==============================================================================

    idStr

==============================================================================
*/

TEST( strings, Construct ) {
	CHECK_EQ( idStr( "monster", 1, 4 ), "ons" );
	CHECK_EQ( idStr( "monster", -3, 100 ), "monster" );
	CHECK_EQ( idStr( "monster", 5, 2 ), "" );
	CHECK_EQ( idStr( true ), "1" );
	CHECK_EQ( idStr( 'x' ), "x" );
	CHECK_EQ( idStr( -12 ), "-12" );
	CHECK_EQ( idStr( 4000000000u ), "4000000000" );
}

// a float in a string is what a saved game, a map or a cvar keeps of it
TEST( strings, Floats ) {
	CHECK_EQ( idStr( 1.0f ), "1" );
	CHECK_EQ( idStr( 0.5f ), "0.5" );
	CHECK_EQ( idStr( -0.1f ), "-0.1" );
	CHECK_EQ( idStr( 1e-3f ), "0.001" );
	CHECK_EQ( idStr( 1.0f / 3.0f ), "0.333333" );
	CHECK_EQ( idStr( 123456.789f ), "123456.789062" );
	CHECK_EQ( idStr( "x" ) + 0.1f, "x0.100000" );

	const idVec3 vector( 1.0f, -2.5f, 1.0f / 3.0f );
	CHECK_EQ( vector.ToString(), "1 -2.5 0.33" );
	CHECK_EQ( vector.ToString( 0 ), "1 -2 0" );
	CHECK_EQ( vector.ToString( 6 ), "1 -2.5 0.333333" );
	CHECK_EQ( vector.ToString( 9 ), "1 -2.5 0.333333343" );

	// a negative zero keeps its sign
	CHECK_EQ( idVec2( -0.001f, 1e10f ).ToString(), "-0 10000000000" );
}

TEST( strings, Append ) {
	idStr text;

	text += "a";
	text += 'b';
	text += 12;
	text += true;
	text += 7u;
	CHECK_EQ( text, "ab12true7" );
	CHECK_EQ( text + 0.5f, "ab12true70.500000" );
	CHECK_EQ( text + false, "ab12true7false" );

	text.Append( "xyz", 2 );
	text.Insert( '<', 0 );
	text.Insert( "--", 3 );
	text.Insert( '>', 1000 );
	CHECK_EQ( text, "<ab--12true7xy>" );

	text.CapLength( 3 );
	CHECK_EQ( text, "<ab" );
	text.Fill( '=', 5 );
	CHECK_EQ( text, "=====" );

	// from inside itself
	text = "maps/game/mars_city1";
	text = text.c_str() + 10;
	CHECK_EQ( text, "mars_city1" );
	CHECK_EQ( text.Length(), 10 );

	// and longer than it was
	text = "0123456789";
	for ( int i = 0; i < 3; i++ ) {
		text.Append( text.c_str() + 5 );
	}
	CHECK_EQ( text,
		"0123456789"
		"56789"
		"5678956789"
		"56789567895678956789" );
	text = "0123456789";
	text.Insert( text.c_str() + 8, 1 );
	text += text;
	CHECK_EQ( text, "089123456789089123456789" );

	// no more than there is
	text = "ab";
	text.Append( "cd", 10 );
	CHECK_EQ( text.Length(), 4 );

	char buffer[8] = "abc";
	idStr::Append( buffer, sizeof( buffer ), "defghijk" );
	CHECK_EQ( buffer, "abcdefg" );
}

// the inside buffer holds 19 characters, then it grows by 32
TEST( strings, Allocation ) {
	idStr text( "0123456789012345678" );

	CHECK_EQ( text.Allocated(), 0 );
	text += "9";
	CHECK_EQ( text.Allocated(), 32 );
	text = "short";
	CHECK_EQ( text.Allocated(), 32 );
	text.Clear();
	CHECK_EQ( text.Allocated(), 0 );
}

TEST( strings, Move ) {
	const char *const text = "too long for the buffer inside";
	idStr             from( text );
	const char *const memory = from.c_str();

	idStr to( std::move( from ) );
	CHECK( to.c_str() == memory );
	from = "used again, and long enough to need memory";

	from = std::move( to );
	CHECK_EQ( from, text );

	idStr shortText( "short" );
	from = std::move( shortText );
	CHECK_EQ( from, "short" );

	// freed memory is not counted as room
	from = text;
	from.FreeData();
	from = text;
	CHECK_EQ( from, text );
}

// -1, 0 or 1. Names are sorted by these
TEST( strings, Compare ) {
	CHECK_EQ( idStr::Cmp( "a", "b" ), -1 );
	CHECK_EQ( idStr::Cmp( "b", "a" ), 1 );
	CHECK_EQ( idStr::Cmp( "a", "A" ), 1 );
	CHECK_EQ( idStr::Cmp( "a", "ab" ), -1 );
	CHECK_EQ( idStr::Icmp( "Ab", "aB" ), 0 );
	CHECK_EQ( idStr::Icmp( "a_", "aZ" ), -1 );
	CHECK_EQ( idStr::Cmpn( "abc", "abd", 2 ), 0 );
	CHECK_EQ( idStr::Icmpn( "ABc", "abd", 3 ), -1 );
	CHECK_EQ( idStr::IcmpNoColor( "^1Na^2me", "name" ), 0 );

	// char is signed, so other languages sort before ASCII
	CHECK_EQ( idStr::Cmp( "\xe9", "a" ), -1 );

	CHECK_EQ( idStr( "monster_imp" ).CmpPrefix( "monster" ), 0 );
	CHECK_EQ( idStr( "Monster_imp" ).CmpPrefix( "monster" ), -1 );
	CHECK_EQ( idStr( "Monster_imp" ).IcmpPrefix( "monster" ), 0 );

	// slashes are the same, a folder goes before a file
	CHECK_EQ( idStr::IcmpPath( "A\\b", "a/B" ), 0 );
	CHECK_EQ( idStr::IcmpPath( "a/z", "b" ), -1 );
	CHECK_EQ( idStr::IcmpPath( "z/a", "b" ), -1 );
	CHECK_EQ( idStr::IcmpPath( "b", "z/a" ), 1 );
	CHECK_EQ( idStr::IcmpnPath( "a\\bc", "a/bd", 3 ), 0 );
}

TEST( strings, Search ) {
	const idStr text = "one two One";

	CHECK_EQ( text.Find( 'o' ), 0 );
	CHECK_EQ( text.Find( 'o', 1 ), 6 );
	CHECK_EQ( text.Find( 'z' ), -1 );
	CHECK_EQ( text.Last( 'e' ), 10 );
	CHECK_EQ( text.Find( "One" ), 8 );
	CHECK_EQ( text.Find( "ONE", false ), 0 );
	CHECK_EQ( text.Find( "ONE", false, 1 ), 8 );
	CHECK_EQ( text.Find( "One", true, 0, 9 ), -1 );
	CHECK_EQ( text.Find( "" ), 0 );

	CHECK_EQ( text.Left( 3 ), "one" );
	CHECK_EQ( text.Right( 3 ), "One" );
	CHECK_EQ( text.Mid( 4, 3 ), "two" );
	CHECK_EQ( text.Mid( 8, 100 ), "One" );
	CHECK_EQ( text.Mid( 11, 1 ), "" );
}

TEST( strings, Filter ) {
	CHECK( idStr::Filter( "*.map", "maps/a.map", true ) );
	CHECK( !idStr::Filter( "*.MAP", "maps/a.map", true ) );
	CHECK( idStr::Filter( "*.MAP", "maps/a.map", false ) );
	CHECK( idStr::Filter( "r_*", "r_mode", false ) );
	CHECK( !idStr::Filter( "r_*", "s_volume", false ) );
	CHECK( idStr::Filter( "g_?oo", "g_foo", true ) );
	CHECK( !idStr::Filter( "g_??", "g_f", true ) );
	CHECK( idStr::Filter( "[a-c]x", "bx", true ) );
	CHECK( !idStr::Filter( "[a-c]x", "dx", true ) );
	CHECK( idStr::Filter( "*mode*", "r_customMode", false ) );
	CHECK( idStr::Filter( "[[x", "[x", true ) );

	// the end is open: listCvars and the like show more than was asked for
	CHECK( idStr::Filter( "r_mode", "r_modeSwitch", false ) );
}

TEST( strings, Strip ) {
	idStr text = "  xx-text-xx  ";

	text.Strip( ' ' );
	CHECK_EQ( text, "xx-text-xx" );
	text.StripLeading( "xx-" );
	CHECK_EQ( text, "text-xx" );
	CHECK( text.StripTrailingOnce( "x" ) );
	CHECK_EQ( text, "text-x" );
	CHECK( !text.StripLeadingOnce( "x" ) );
	text.StripTrailing( "x" );
	CHECK_EQ( text, "text-" );

	text = "line \t\r\n";
	text.StripTrailingWhitespace();
	CHECK_EQ( text, "line" );

	text = "\"quoted\"";
	CHECK_EQ( text.StripQuotes(), "quoted" );
	text = "\"half";
	CHECK_EQ( text.StripQuotes(), "half" );
	text = "\"";
	CHECK_EQ( text.StripQuotes(), "" );

	text = "a.b.a.b";
	text.Replace( "a.", "longer/" );
	CHECK_EQ( text, "longer/b.longer/b" );
	text.Replace( "longer/", "" );
	CHECK_EQ( text, "b.b" );
	text.Replace( "", "x" );
	CHECK_EQ( text, "b.b" );
}

TEST( strings, Paths ) {
	idStr path = "models\\weapons/gun.view.md5mesh";
	idStr part;

	path.BackSlashesToSlashes();
	path.ExtractFilePath( part );
	CHECK_EQ( part, "models/weapons/" );
	path.ExtractFileName( part );
	CHECK_EQ( part, "gun.view.md5mesh" );
	path.ExtractFileBase( part );
	CHECK_EQ( part, "gun" );
	path.ExtractFileExtension( part );
	CHECK_EQ( part, "md5mesh" );

	path.SetFileExtension( "proc" );
	CHECK_EQ( path, "models/weapons/gun.view.proc" );
	path.StripAbsoluteFileExtension();
	CHECK_EQ( path, "models/weapons/gun" );
	path.DefaultFileExtension( ".tga" );
	path.DefaultFileExtension( ".jpg" );
	CHECK_EQ( path, "models/weapons/gun.tga" );
	path.StripFilename();
	CHECK_EQ( path, "models/weapons" );
	path.StripPath();
	CHECK_EQ( path, "weapons" );

	path.AppendPath( "/a\\b" );
	CHECK_EQ( path, "weapons/a/b" );
	path.DefaultPath( "root/" );
	CHECK_EQ( path, "root/weapons/a/b" );
	path = "/abs";
	CHECK_EQ( path.DefaultPath( "root/" ), "/abs" );

	idStr media;
	idStr::StripMediaName( "Textures\\Base\\Wall.tga", media );
	CHECK_EQ( media, "textures/base/wall" );

	CHECK( idStr::CheckExtension( "a/b.TGA", ".tga" ) );
	CHECK( !idStr::CheckExtension( "a/b.tga", ".jpg" ) );
	CHECK( !idStr::CheckExtension( "a/b_tga", ".tga" ) );
	CHECK( !idStr::CheckExtension( "ga", ".tga" ) );

	// the dot belongs to a folder
	path = "v1.2/gun";
	path.ExtractFileExtension( part );
	CHECK_EQ( part, "" );
	path.StripFileExtension();
	CHECK_EQ( path, "v1.2/gun" );
	path.DefaultFileExtension( ".tga" );
	CHECK_EQ( path, "v1.2/gun.tga" );
}

TEST( strings, Colors ) {
	idStr name = "^1Red^0^7Name";

	CHECK_EQ( name.LengthWithoutColors(), 7 );
	CHECK_EQ( name.RemoveColors(), "RedName" );
	CHECK( idStr::IsColor( "^2" ) );
	CHECK( !idStr::IsColor( "^ " ) );
	CHECK( idStr::ColorForIndex( '2' ) == idVec4( 0.0f, 1.0f, 0.0f, 1.0f ) );
}

TEST( strings, Numbers ) {
	CHECK( idStr::IsNumeric( "-12.5" ) );
	CHECK( !idStr::IsNumeric( "1.2.3" ) );
	CHECK( !idStr::IsNumeric( "1e5" ) );
	CHECK( !idStr::IsNumeric( "+1" ) );

	// an empty string is a number for callers that check a value first
	CHECK( idStr::IsNumeric( "" ) );
	CHECK( !idStr::IsNumeric( "-" ) );
	CHECK( !idStr::IsNumeric( "." ) );

	CHECK_EQ( idStr::FormatNumber( 7 ), "          7" );
	CHECK_EQ( idStr::FormatNumber( 1000 ), "      1,000" );
	CHECK_EQ( idStr::FormatNumber( 1234567890 ), "1,234,567,890" );
	CHECK_EQ( idStr::FormatNumber( 1000000 ), "  1,000,000" );
	CHECK_EQ( idStr::FormatNumber( -999 ), "       -999" );
	CHECK_EQ( idStr::FormatNumber( -1234567 ), " -1,234,567" );

	idStr size;
	size.BestUnit( "%.2f", 3.0f * 1024.0f * 1024.0f, MEASURE_SIZE );
	CHECK_EQ( size, "3.00 MB" );
	size.BestUnit( "%.0f", 1024.0f, MEASURE_BANDWIDTH );
	CHECK_EQ( size, "1024 B/s" );
	size.SetUnit( "%.1f", 1536.0f, 1, MEASURE_SIZE );
	CHECK_EQ( size, "1.5 KB" );
}

TEST( strings, Printf ) {
	char buffer[8];

	CHECK_EQ( idStr::snPrintf( buffer, sizeof( buffer ), "%d", 1234567 ), 7 );
	CHECK_EQ( buffer, "1234567" );

	// too long: a warning, cut, and the size of the buffer is returned
	const int numWarnings = Test_NumWarnings();
	CHECK_EQ( idStr::snPrintf( buffer, sizeof( buffer ), "%d", 12345678 ), 8 );
	CHECK_EQ( buffer, "1234567" );
	CHECK_EQ( Test_NumWarnings(), numWarnings + 1 );

	// so are the ones longer than the buffers inside
	idStr big;
	big.Fill( 'x', 40000 );
	CHECK_EQ(
		idStr::snPrintf( buffer, sizeof( buffer ), "%s", big.c_str() ), 8 );
	CHECK_EQ( buffer, "xxxxxxx" );
	CHECK_EQ( strlen( va( "%s", big.c_str() ) ), 16383 );
	CHECK_EQ( Test_NumWarnings(), numWarnings + 3 );

	// an idStr takes everything, also a part of itself
	idStr text;
	CHECK_EQ( sprintf( text, "%s!", big.c_str() ), 40001 );
	CHECK_EQ( text.Length(), 40001 );
	sprintf( text, "<%s>", text.c_str() );
	CHECK_EQ( text.Length(), 40003 );
	CHECK_EQ( text.Right( 3 ), "x!>" );

	// va has four buffers
	const char *first = va( "%d", 1 );
	va( "%d", 2 );
	va( "%d", 3 );
	va( "%d", 4 );
	CHECK_EQ( first, "1" );
	va( "%d", 5 );
	CHECK_EQ( first, "5" );
}

// declarations, dictionaries and events are found by these. The order in
// the hash tables decides which of two equal names wins
TEST( strings, Hashes ) {
	CHECK_EQ( idStr::Hash( "" ), 0 );
	CHECK_EQ( idStr::Hash( "a" ), 97 * 119 );
	CHECK_EQ( idStr::Hash( "classname" ), 116979 );
	CHECK_EQ( idStr::Hash( "ClassName" ), 109203 );
	CHECK_EQ( idStr::IHash( "ClassName" ), 116979 );
	CHECK_EQ( idStr::Hash( "classname", 5 ), 64653 );
	CHECK_EQ( idStr( "Textures\\Base/Wall.tga" ).FileNameHash(),
		idStr( "textures/base/wall" ).FileNameHash() );
	CHECK_EQ( idStr( "textures/base/wall" ).FileNameHash(), 270 );

	// char is signed
	CHECK_EQ( idStr::Hash( "\xff" ), -119 );
}

/*
==============================================================================

    idDict

==============================================================================
*/

/*
================
MakeDict
================
*/
static idDict MakeDict() {
	idDict dict;

	dict.Set( "origin", "1 2 3" );
	dict.Set( "target0", "a" );
	dict.Set( "Target1", "b" );
	dict.Set( "health", "25.9" );
	dict.Set( "target2", "c" );
	return dict;
}

TEST( strings, DictOrder ) {
	idDict dict = MakeDict();

	// a new value stays in the old place
	dict.Set( "TARGET0", "z" );
	CHECK_EQ( dict.GetKeyVal( 1 )->GetKey(), "target0" );
	CHECK_EQ( dict.GetKeyVal( 1 )->GetValue(), "z" );

	idStr targets;
	for ( const idKeyValue *kv = dict.MatchPrefix( "target" ); kv;
		kv = dict.MatchPrefix( "target", kv ) ) {
		targets += kv->GetValue();
	}
	CHECK_EQ( targets, "zbc" );

	dict.Delete( "target0" );
	CHECK_EQ( dict.FindKeyIndex( "target2" ), 3 );
	CHECK_EQ( dict.FindKeyIndex( "target0" ), -1 );

	idDict defaults;
	defaults.Set( "health", "100" );
	defaults.Set( "speed", "10" );
	dict.SetDefaults( &defaults );
	CHECK_EQ( dict.GetInt( "health" ), 25 );
	CHECK_EQ( dict.GetInt( "speed" ), 10 );
	CHECK_EQ( dict.FindKeyIndex( "speed" ), 4 );

	dict.Copy( defaults );
	CHECK_EQ( dict.GetInt( "health" ), 100 );
	CHECK_EQ( dict.GetNumKeyVals(), 5 );

	idDict moved;
	moved.TransferKeyValues( dict );
	CHECK_EQ( dict.GetNumKeyVals(), 0 );
	CHECK_EQ( moved.GetNumKeyVals(), 5 );

	const idDict given( std::move( moved ) );
	// NOLINTNEXTLINE(bugprone-use-after-move): empty is what is promised
	CHECK_EQ( moved.GetNumKeyVals(), 0 );
	moved = given;
	CHECK_EQ( moved.Checksum(), given.Checksum() );

	idStr keys;
	for ( const idKeyValue &pair : given ) {
		keys += pair.GetKey() + " ";
	}
	CHECK_EQ( keys, "origin Target1 health target2 speed " );

	idRandom random( 5 );
	idStr    picked;
	for ( int i = 0; i < 8; i++ ) {
		picked += moved.RandomPrefix( "target", random );
	}
	CHECK_EQ( picked, "bcbcbcbc" );
}

// found without case, written as this dictionary spells it
TEST( strings, DictSpelling ) {
	idDict lower, upper;

	lower.Set( "model", "a" );
	upper.Set( "MODEL", "a" );
	CHECK_EQ( upper.GetString( "model" ), "a" );
	CHECK_EQ( lower.GetKeyVal( 0 )->GetKey(), "model" );
	CHECK_EQ( upper.GetKeyVal( 0 )->GetKey(), "MODEL" );
}

TEST( strings, DictValues ) {
	idDict dict;
	idMat3 axis;

	dict.Set( "int", "0x10" );
	dict.Set( "float", " -1.5e1x" );
	dict.Set( "yes", "2" );
	dict.Set( "word", "true" );
	dict.Set( "short", "4 5" );
	dict.Set( "commas", "1,2,3" );

	// C library rules: no hex, junk after a number is fine, words are 0
	CHECK_EQ( dict.GetInt( "int" ), 0 );
	CHECK_EQ( dict.GetFloat( "float" ), -15.0f );
	CHECK( dict.GetBool( "yes" ) );
	CHECK( !dict.GetBool( "word" ) );
	CHECK( dict.GetVector( "short" ) == idVec3( 4.0f, 5.0f, 0.0f ) );
	CHECK( dict.GetVector( "commas" ) == idVec3( 1.0f, 0.0f, 0.0f ) );
	CHECK( dict.GetVector( "none" ) == vec3_origin );
	CHECK( dict.GetVector( "none", "7 8 9" ) == idVec3( 7.0f, 8.0f, 9.0f ) );
	CHECK( !dict.GetMatrix( "none", nullptr, axis ) );
	CHECK( axis == mat3_identity );
	CHECK_EQ( dict.GetString( "none" ), "" );

	// there is no empty key, and no null value
	dict.Set( "", "x" );
	CHECK_EQ( dict.FindKeyIndex( "" ), -1 );
	dict.Set( "null", nullptr );
	CHECK_EQ( dict.FindKeyIndex( "null" ), 6 );
	CHECK_EQ( dict.GetString( "null", "?" ), "" );

	// how the setters write
	dict.SetFloat( "f", 0.1f );
	dict.SetFloat( "third", 1.0f / 3.0f );
	dict.SetBool( "b", true );
	dict.SetVector( "v", idVec3( 0.125f, -3.0f, 1.0f / 3.0f ) );
	dict.SetAngles( "a", idAngles( 0.0f, 90.0f, 0.0f ) );
	dict.SetMatrix( "m", mat3_identity );
	CHECK_EQ( dict.GetString( "f" ), "0.100000" );
	CHECK_EQ( dict.GetString( "third" ), "0.333333" );
	CHECK_EQ( dict.GetString( "b" ), "1" );
	CHECK_EQ( dict.GetString( "v" ), "0.12 -3 0.33" );
	CHECK_EQ( dict.GetString( "a" ), "0 90 0" );
	CHECK_EQ( dict.GetString( "m" ), "1 0 0 0 1 0 0 0 1" );
}

TEST( strings, DictParse ) {
	static const char text[] =
		"{ \"classname\" \"light\"\n \"light\" \"300\" \"Light\" \"200\" }";
	idParser parser( text, strlen( text ), "dict", LEXFL_NOSTRINGCONCAT );
	idDict   dict;

	// a key given twice is an error, but the last value wins
	CHECK( !dict.Parse( parser ) );
	CHECK_EQ( dict.GetNumKeyVals(), 2 );
	CHECK_EQ( dict.GetInt( "light" ), 200 );
}

TEST( strings, DictBytes ) {
	const idDict  dict = MakeDict();
	idFile_Memory file( "dict" );

	// a count and strings with their zeros
	dict.WriteToFileHandle( &file );
	static const char expected[] = "\5\0\0\0"
								   "origin\0"
								   "1 2 3\0"
								   "target0\0"
								   "a\0"
								   "Target1\0"
								   "b\0"
								   "health\0"
								   "25.9\0"
								   "target2\0"
								   "c";
	CHECK_EQ( file.Length(), sizeof( expected ) );
	CHECK( memcmp( file.GetDataPtr(), expected, sizeof( expected ) ) == 0 );

	file.MakeReadOnly();
	idDict read;
	read.ReadFromFileHandle( &file );
	CHECK_EQ( read.GetNumKeyVals(), 5 );
	CHECK_EQ( read.Checksum(), dict.Checksum() );
	CHECK_EQ( static_cast<unsigned int>( dict.Checksum() ), 0xdd89a957 );

	// the order does not count
	idDict other;
	other.Set( "b", "2" );
	other.Set( "a", "1" );
	idDict sorted;
	sorted.Set( "a", "1" );
	sorted.Set( "b", "2" );
	CHECK_EQ( other.Checksum(), sorted.Checksum() );
	CHECK_EQ( static_cast<unsigned int>( other.Checksum() ),
		CRC32_BlockChecksum( "a1b2", 4 ) );
}

/*
==============================================================================

    Console arguments, languages

==============================================================================
*/

TEST( strings, CmdArgs ) {
	idCmdArgs args( "bind F1 \"say hi\"; set r_mode -1 // rest", false );

	CHECK_EQ( args.Argc(), 7 );
	CHECK_EQ( args.Argv( 2 ), "say hi" );
	CHECK_EQ( args.Argv( 3 ), ";" );
	CHECK_EQ( args.Argv( 6 ), "-1" );
	CHECK_EQ( args.Argv( 7 ), "" );
	CHECK_EQ( args.Argv( -1 ), "" );
	CHECK_EQ( args.Args(), "F1 say hi ; set r_mode -1" );
	CHECK_EQ( args.Args( 1, 2 ), "F1 say hi" );
	CHECK_EQ( args.Args( 1, 2, true ), "\"F1\" \"say hi\"" );

	const idCmdArgs copy = args;
	CHECK( copy.Argv( 0 ) != args.Argv( 0 ) );
	args.AppendArg( "last" );
	CHECK_EQ( args.Argv( 7 ), "last" );
	CHECK_EQ( copy.Argc(), 7 );

	// paths and addresses are one word
	args.TokenizeString( "map game/mars_city1 127.0.0.1:27666 a\\b", false );
	CHECK_EQ( args.Argc(), 4 );
	CHECK_EQ( args.Argv( 1 ), "game/mars_city1" );
	CHECK_EQ( args.Argv( 2 ), "127.0.0.1:27666" );
	CHECK_EQ( args.Args( 3, -1, true ), "\"a\\\\b\"" );

	args.TokenizeString( "a - 1 1.5-2", false );
	CHECK_EQ( args.Args( 0 ), "a -1 1.5 -2" );
	args.TokenizeString( "a - 1 1.5-2", true );
	CHECK_EQ( args.Args( 0 ), "a - 1 1.5-2" );

	// $ is the value of a cvar, and there are none here
	args.TokenizeString( "echo $r_mode", false );
	CHECK_EQ( args.Args(), "<unknown>" );

	// what does not fit is dropped
	idStr many;
	for ( int i = 0; i < 100; i++ ) {
		many += "x ";
	}
	args.TokenizeString( many, false );
	CHECK_EQ( args.Argc(), 64 );
	args.AppendArg( "x" );
	CHECK_EQ( args.Argc(), 64 );

	// as long as a command can be, all of it to be escaped
	many.Fill( '\\', 2047 );
	args.TokenizeString( many, true );
	CHECK_EQ( strlen( args.Args( 0, -1, true ) ), 2 * 2047 + 2 );
	args.AppendArg( "x" );
	CHECK_EQ( args.Argc(), 1 );
}

TEST( strings, LangDict ) {
	idLangDict dict;

	Test_WriteFile( "strings/test.lang",
		"// a comment\n{\n"
		"\t\"#str_00100\"\t\"Hello\\tthere\"\n"
		"\t\"#str_00207\"\t\"two \"\n\t\t\\\n\t\t\"lines\"\n"
		"}\n" );
	CHECK( dict.Load( "strings/test.lang" ) );
	CHECK( !dict.Load( "strings/missing.lang", false ) );

	CHECK_EQ( dict.GetNumKeyVals(), 2 );
	CHECK_EQ( dict.GetString( "#str_00100" ), "Hello\tthere" );
	CHECK_EQ( dict.GetString( "#str_00207" ), "two lines" );
	CHECK_EQ( dict.GetString( "plain" ), "plain" );
	CHECK_EQ( dict.GetString( nullptr ), "" );

	const int numWarnings = Test_NumWarnings();
	CHECK_EQ( dict.GetString( "#str_99999" ), "#str_99999" );
	CHECK_EQ( Test_NumWarnings(), numWarnings + 1 );

	// new ones are longer than the old, 8 digits and not 5
	CHECK_EQ( dict.AddString( "New" ), "#str_00000208" );
	CHECK_EQ( dict.AddString( "New" ), "#str_00000208" );
	CHECK_EQ( dict.AddString( "$cvar" ), "$cvar" );
	CHECK_EQ( dict.AddString( "12:30" ), "12:30" );
	CHECK_EQ( dict.AddString( "GUI::x" ), "GUI::x" );
	CHECK_EQ( dict.AddString( "x" ), "x" );

	dict.Save( "strings/saved.lang" );
	CHECK_EQ( Test_ReadFile( "strings/saved.lang" ),
		"// string table\n// english\n//\n\n{\n"
		"\t\"#str_00100\"\t\"Hello\\tthere\"\n"
		"\t\"#str_00207\"\t\"two lines\"\n"
		"\t\"#str_00000208\"\t\"New\"\n"
		"\n}\n" );

	// what was saved can be read again
	dict.AddKeyVal( "#str_00300", "a \"quote\" and a \\" );
	dict.Save( "strings/saved.lang" );
	const idLangDict saved = dict;
	CHECK( dict.Load( "strings/saved.lang" ) );
	CHECK_EQ( dict.GetNumKeyVals(), saved.GetNumKeyVals() );
	CHECK_EQ( dict.GetString( "#str_00300" ), "a \"quote\" and a \\" );
}
