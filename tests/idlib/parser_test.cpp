#include "../../idlib/precompiled.h"

#include "../Test.h"

/*
==============================================================================

    Lexer and parser

    Every text file of the game goes through these: maps, materials,
    declarations, scripts and GUIs.

==============================================================================
*/

/*
================
Tokens

All tokens with their type: s string, l literal, n number, w word,
p punctuation
================
*/
template<class source_t>
static idStr Tokens( source_t &source ) {
	static const char types[] = "?slnwp";
	idStr             text;
	idToken           token;

	while ( source.ReadToken( &token ) ) {
		text += va( "%c:%s ", types[token.type], token.c_str() );
	}
	text.StripTrailing( ' ' );
	return text;
}

static idStr Lex( const char *text, int flags = 0 ) {
	idLexer lexer( text, strlen( text ), "lexer", flags );
	return Tokens( lexer );
}

static idStr Preprocess( const char *text, int flags = 0 ) {
	idParser parser( text, strlen( text ), "parser", flags );
	return Tokens( parser );
}

TEST( parser, LexerTokens ) {
	CHECK_EQ( Lex( "a_1 'x' \"y z\" 12 { }" ), "w:a_1 l:x s:y z n:12 p:{ p:}" );

	// the longest punctuation wins
	CHECK_EQ( Lex( "a>>=b<<c->d::e...f&&!g" ),
		"w:a p:>>= w:b p:<< w:c p:-> w:d p::: w:e p:... w:f p:&& p:! w:g" );
	CHECK_EQ( Lex( "$a#b##c\\" ), "p:$ w:a p:# w:b p:## w:c p:\\" );

	// a minus is never a part of the number
	CHECK_EQ( Lex( "-1-2" ), "p:- n:1 p:- n:2" );
	CHECK_EQ( Lex( ".5 1. 1.5e-2 0x1fG" ), "n:.5 n:1. n:1.5e-2 n:0x1f w:G" );

	// an upper case exponent is not a part of the number, an 8 not octal
	CHECK_EQ( Lex( "1E5 08" ), "n:1 w:E5 n:0 n:8" );

	// other languages outside of quotes are white space
	CHECK_EQ( Lex( "a\xc3\xa9"
				   "b \"\xc3\xa9\"" ),
		"w:a w:b s:\xc3\xa9" );
}

TEST( parser, LexerFlags ) {
	static const char path[] = "textures/base:a.b\\c 1.2.3.4:80 /x";

	CHECK_EQ( Lex( path, LEXFL_ALLOWPATHNAMES | LEXFL_ALLOWIPADDRESSES ),
		"w:textures/base:a.b\\c n:1.2.3.4:80 w:/x" );
	CHECK_EQ( Lex( "a/b" ), "w:a p:/ w:b" );
	CHECK_EQ( Lex( "2x 2x", LEXFL_ALLOWNUMBERNAMES ), "w:2x w:2x" );
	CHECK_EQ( Lex( "2x" ), "n:2 w:x" );
	CHECK_EQ( Lex( "a-b 1 \"c d\"", LEXFL_ONLYSTRINGS ), "w:a-b w:1 s:c d" );

	CHECK_EQ( Lex( "\"a\" \"b\"" ), "s:ab" );
	CHECK_EQ( Lex( "\"a\" \"b\"", LEXFL_NOSTRINGCONCAT ), "s:a s:b" );
	CHECK_EQ( Lex( "\"a\" \\\n\"b\" \"c\"",
				  LEXFL_NOSTRINGCONCAT | LEXFL_ALLOWBACKSLASHSTRINGCONCAT ),
		"s:ab s:c" );

	CHECK_EQ( Lex( "\"a\\tb\\x41\\66\\\\\"" ), "s:a\tbAB\\" );
	CHECK_EQ( Lex( "\"a\\tb\"", LEXFL_NOSTRINGESCAPECHARS ), "s:a\\tb" );
}

TEST( parser, LexerNumbers ) {
	static const char text[] =
		"10 0x1F 017 0b101 1.5 2.5f 1.5e3 25e-2 7ul 192.168.1.2:80";
	idLexer lexer( text, strlen( text ), "numbers", LEXFL_ALLOWIPADDRESSES );
	idToken token;

	static const struct {
		int   subtype;
		int   intValue;
		float floatValue;
	} expected[] = {
		{ TT_INTEGER | TT_DECIMAL, 10, 10.0f },
		{ TT_INTEGER | TT_HEX, 31, 31.0f },
		{ TT_INTEGER | TT_OCTAL, 15, 15.0f },
		{ TT_INTEGER | TT_BINARY, 5, 5.0f },
		{ TT_FLOAT | TT_DECIMAL | TT_DOUBLE_PRECISION, 1, 1.5f },
		{ TT_FLOAT | TT_DECIMAL | TT_SINGLE_PRECISION, 2, 2.5f },
		{ TT_FLOAT | TT_DECIMAL | TT_DOUBLE_PRECISION, 1500, 1500.0f },
		{ TT_FLOAT | TT_DECIMAL | TT_DOUBLE_PRECISION, 0, 0.25f },
		{ TT_INTEGER | TT_DECIMAL | TT_UNSIGNED | TT_LONG, 7, 7.0f },
	};
	for ( const auto &number : expected ) {
		CHECK( lexer.ReadToken( &token ) );
		CHECK_EQ( token.subtype & ~TT_VALUESVALID, number.subtype );
		CHECK_EQ( token.GetIntValue(), number.intValue );
		CHECK_EQ( token.GetFloatValue(), number.floatValue );
	}

	CHECK( lexer.ReadToken( &token ) );
	CHECK_EQ( token.subtype, TT_IPADDRESS | TT_IPPORT );
}

// the digits are summed up one by one, so a number may be a bit away from
// what strtof makes of it. Maps, physics and AI have always had these values
TEST( parser, LexerFloatBits ) {
	static const char text[] =
		"0.1 0.3 3.14159265 0.017453292 1234.5678 0.0001 99999.99 1e-10 "
		"16777217 0.333333343 123456789.125 3.0e9";
	idLexer      lexer( text, strlen( text ), "floats" );
	idTestDigest digest;
	idToken      token;

	while ( lexer.ReadToken( &token ) ) {
		digest.Add( token.GetFloatValue() );
		digest.Add( token.GetDoubleValue() );
	}
	CHECK_EQ( digest.Get(), 0x35678067 );
}

TEST( parser, LexerCalls ) {
	static const char text[] =
		"one two\nthree 3.9 ( 1 -2 ) ( ( 1 2 ) ( 3 4 ) ) rest of  line\n"
		"skip { a { b } \"}\" } next";
	idLexer lexer( text, strlen( text ), "calls" );
	idToken token;
	idStr   string;

	CHECK( lexer.CheckTokenString( "one" ) );
	CHECK( !lexer.CheckTokenString( "one" ) );
	CHECK( lexer.PeekTokenString( "two" ) );
	CHECK( lexer.ReadTokenOnLine( &token ) && token == "two" );
	CHECK( !lexer.ReadTokenOnLine( &token ) );
	CHECK_EQ( lexer.GetLineNum(), 1 );
	CHECK( lexer.ReadToken( &token ) && token == "three" );
	CHECK_EQ( token.line, 2 );
	CHECK_EQ( token.linesCrossed, 1 );

	// a float is fine as an integer
	CHECK_EQ( lexer.ParseInt(), 3 );

	float m[4];
	CHECK( lexer.Parse1DMatrix( 2, m ) );
	CHECK( m[0] == 1.0f && m[1] == -2.0f );
	CHECK( lexer.Parse2DMatrix( 2, 2, m ) );
	CHECK( m[1] == 2.0f && m[2] == 3.0f );

	CHECK_EQ( lexer.ParseRestOfLine( string ), "rest of line" );
	CHECK( lexer.ExpectTokenString( "skip" ) );
	CHECK( lexer.SkipBracedSection() );
	CHECK( lexer.ReadToken( &token ) && token == "next" );
	lexer.UnreadToken( &token );
	CHECK( lexer.ReadToken( &token ) && token == "next" );
	CHECK( !lexer.ReadToken( &token ) );
	CHECK( lexer.EndOfFile() );

	CHECK( !lexer.HadError() );
	lexer.Reset();
	lexer.SetFlags( LEXFL_NOERRORS );
	CHECK( lexer.SkipUntilString( "skip" ) );
	CHECK( !lexer.ExpectTokenString( "}" ) );
}

TEST( parser, LexerBraces ) {
	static const char text[] = "{\n\ta \"b\"\n\t{ -1 }\n}\n{\n  x{\n  y\n  }}";
	idLexer           lexer( text, strlen( text ), "braces" );
	idStr             string;

	// tokens with a space after each, lines the DOS way
	lexer.ParseBracedSection( string );
	CHECK_EQ( string, "{\r\na \"b\" \r\n{ - 1 } \r\n} " );

	// the text as it is, with new tabs
	lexer.ParseBracedSectionExact( string, 1 );
	CHECK_EQ( string, "{\n\tx{\n\t\ty\n\t}}" );
}

TEST( parser, LexerErrors ) {
	static const struct {
		const char *text;
		const char *tokens;
	} bad[] = {
		{ "a \"open", "w:a" },
		{ "a \"new\nline\"", "w:a" },
		{ "1.2.3", "" },
		{ "a @ b", "w:a" },
	};

	// a script that is asked not to stop returns no token
	for ( const auto &[text, tokens] : bad ) {
		CHECK_EQ( Lex( text, LEXFL_NOFATALERRORS ), tokens );
	}
}

TEST( parser, Comments ) {
	CHECK_EQ( Lex( "a // b\nc" ), "w:a w:c" );
	CHECK_EQ( Lex( "a /* b\n* / */ c" ), "w:a w:c" );
	CHECK_EQ( Lex( "a //" ), "w:a" );
	CHECK_EQ( Lex( "a / b /* c */" ), "w:a p:/ w:b" );
	CHECK_EQ( Lex( "/* a */b/* c *//* d */e" ), "w:b w:e" );

	// the end of banners in the GUIs and materials of the game
	CHECK_EQ( Lex( "/*****\n** a\n****//\nb" ), "w:b" );

	// a line that ends with a comment is a line
	static const char text[] = "a /* b */\nc";
	idLexer           lexer( text, strlen( text ), "comments" );
	idToken           token;

	CHECK( lexer.ReadToken( &token ) && lexer.ReadToken( &token ) );
	CHECK_EQ( token.line, 2 );
	CHECK_EQ( token.linesCrossed, 1 );
}

// 1.#INF is what printf of Microsoft's library makes of infinity
TEST( parser, LexerFloatExceptions ) {
	static const char text[] = "1.#INF 1.#IND 1.#QNAN00 1.5";
	idLexer           lexer(
        text, strlen( text ), "exceptions", LEXFL_ALLOWFLOATEXCEPTIONS );
	idToken token;

	CHECK( lexer.ReadToken( &token ) && token == "1.#INF" );
	CHECK_EQ( token.GetFloatValue(), idMath::INFINITY );
	CHECK_EQ( token.GetIntValue(), 0 );
	CHECK( lexer.ReadToken( &token ) && token == "1.#IND" );
	CHECK( token.GetFloatValue() != token.GetFloatValue() );
	CHECK( lexer.ReadToken( &token ) && token == "1.#QNAN00" );
	CHECK( lexer.ReadToken( &token ) && token == "1.5" );

	CHECK_EQ( Lex( "1.#INF 2", LEXFL_NOFATALERRORS ), "n:1.#INF n:2" );
}

TEST( parser, LexerLimits ) {
	static const char text[] = "-2147483648 5000000000.0 1e30 1.2.3.45678";
	idLexer lexer( text, strlen( text ), "limits", LEXFL_ALLOWIPADDRESSES );
	idToken token;

	CHECK_EQ( lexer.ParseInt(), INT_MIN );

	// the low bits of a float that is too large
	CHECK_EQ( lexer.ParseInt(), 705032704 );
	CHECK_EQ( lexer.ParseInt(), 0 );
	CHECK( lexer.ReadToken( &token ) );
	CHECK_EQ( token.subtype, TT_IPADDRESS );
	token.GetIntValue();

	CHECK_EQ( Lex( "'\\x41414141414141' '\\99999999999'" ), "l:\xff\xff" );
}

TEST( parser, LexerPunctuations ) {
	static const punctuation_t arrows[] = {
		{ "=>", 1 },
		{ "\xc2\xab", 2 },
		{ nullptr, 0 },
	};
	idLexer lexer;

	// a lexer keeps them for the next script
	lexer.SetPunctuations( arrows );
	for ( int i = 0; i < 2; i++ ) {
		CHECK( lexer.LoadMemory( "a=>b", 4, "arrows" ) );
		CHECK_EQ( Tokens( lexer ), "w:a p:=> w:b" );
		lexer.FreeSource();
	}
	CHECK_EQ( lexer.GetPunctuationId( "\xc2\xab" ), 2 );
	lexer.SetPunctuations( nullptr );
	CHECK( lexer.LoadMemory( "a>>=b", 5, "default" ) );
	CHECK_EQ( Tokens( lexer ), "w:a p:>>= w:b" );
}

/*
==============================================================================

    Preprocessor

==============================================================================
*/

TEST( parser, Defines ) {
	CHECK_EQ( Preprocess( "#define A 1 + 2\nA A\n#undef A\nA" ),
		"n:1 p:+ n:2 n:1 p:+ n:2 w:A" );
	CHECK_EQ(
		Preprocess( "#define TWO( a, b ) b a\nTWO( x y, z )" ), "w:z w:x w:y" );
	CHECK_EQ( Preprocess( "#define STR( a ) #a\nSTR( x + 1 )" ), "s:x+1" );
	CHECK_EQ(
		Preprocess( "#define JOIN( a, b ) a ## b\nJOIN( x, 1 )" ), "w:x1" );
	CHECK_EQ( Preprocess( "#define LONG a \\\nb\nLONG" ), "w:a w:b" );

	// a define inside another one
	CHECK_EQ( Preprocess( "#define B 2\n#define A B B\nA" ), "n:2 n:2" );
	CHECK_EQ( Preprocess( "#define A A x\nA" ), "w:A w:x" );

	// defines that stand for each other are an error
	CHECK_EQ(
		Preprocess( "#define A B\n#define B A\nA", LEXFL_NOFATALERRORS ), "" );
	CHECK_EQ( Preprocess( "#define A B B\n#define B A A\n#if A\nx\n#endif",
				  LEXFL_NOFATALERRORS ),
		"" );

	// many of them in a row are not
	idStr row = "#define D0 5\n";
	for ( int i = 1; i < 100; i++ ) {
		row += va( "#define D%d D%d\n", i, i - 1 );
	}
	CHECK_EQ( Preprocess( row + "D99 D99" ), "n:5 n:5" );

	idParser::AddGlobalDefine( "GLOBAL 7" );
	CHECK_EQ( Preprocess( "GLOBAL" ), "n:7" );
	idParser::AddGlobalDefine( "ANOTHER( a ) a a" );
	CHECK_EQ( Preprocess( "GLOBAL ANOTHER( 1 )" ), "n:7 n:1 n:1" );
	CHECK( idParser::RemoveGlobalDefine( "GLOBAL" ) );
	CHECK_EQ( Preprocess( "GLOBAL" ), "w:GLOBAL" );
	idParser::RemoveAllGlobalDefines();
	CHECK_EQ( Preprocess( "ANOTHER" ), "w:ANOTHER" );

	// before there is a source
	idParser parser;
	parser.AddBuiltinDefines();
	CHECK( parser.AddDefine( "EARLY 3" ) );
	CHECK( parser.LoadMemory( "EARLY __LINE__", 14, "early" ) );
	CHECK_EQ( Tokens( parser ), "n:3 n:1" );
}

TEST( parser, Conditions ) {
	CHECK_EQ( Preprocess( "#define A\n#ifdef A\na\n#else\nb\n#endif" ), "w:a" );
	CHECK_EQ( Preprocess( "#ifndef A\na\n#ifdef B\nb\n#endif\nc\n#endif" ),
		"w:a w:c" );
	CHECK_EQ( Preprocess( "#ifdef A\n#ifndef B\nb\n#endif\n#else\nc\n#endif" ),
		"w:c" );
	CHECK_EQ( Preprocess( "#if 0\na\n#elif 1\nb\n#else\nc\n#endif" ), "w:b" );

	// one branch at most, conditions after it don't matter
	CHECK_EQ(
		Preprocess( "#if 1\na\n#elif 1\nb\n#else\nc\n#endif\nd" ), "w:a w:d" );
	CHECK_EQ(
		Preprocess( "#if 1\na\n#elif NO > 1\nb\n#elif 1\nc\n#endif" ), "w:a" );
	CHECK_EQ( Preprocess( "#if 0\n#if NO\na\n#elif NO\nb\n#else\nc\n#endif\n"
						  "#else\nd\n#endif" ),
		"w:d" );

	static const struct {
		const char *expression;
		bool        value;
	} expressions[] = {
		{ "1 + 2 * 3 == 7", true },
		{ "( 1 + 2 ) * 3 == 9", true },
		{ "10 % 4 == 2 && 7 / 2 == 3", true },
		{ "1 << 4 == 16", true },
		{ "( 6 & 3 ) == 2", true },
		{ "( 6 ^ 3 ) == 5", true },
		{ "-1 < 0", true },
		{ "0 || 0", false },
		{ "!0 && !( 1 == 2 )", true },
		{ "~0 == -1", true },
		{ "( 1 ? 2 : 3 ) == 2", true },
		{ "( 0 ? 2 : 3 ) == 3", true },
		{ "2 - 3 - 4 == -5", true },
		{ "-2147483648 / -1 < 0", true },
		{ "2147483647 + 1 < 0", true },
		{ "defined( A ) || defined B", false },
	};
	for ( const auto &[expression, value] : expressions ) {
		const idStr text = va( "#if %s\nyes\n#else\nno\n#endif", expression );
		CHECK_EQ( Preprocess( text ), value ? "w:yes" : "w:no" );
	}
}

TEST( parser, Evaluate ) {
	CHECK_EQ( Preprocess( "$evalint( 7 / 2 )" ), "n:3" );
	CHECK_EQ( Preprocess( "$evalfloat( 7 / 2 )" ), "n:3.50" );
	CHECK_EQ( Preprocess( "$evalfloat( 1 / 0.5 )" ), "n:2.00" );
	CHECK_EQ( Preprocess( "#define A 3\n$evalint( A - 5 )" ), "p:- n:2" );
	CHECK_EQ( Preprocess( "#eval 2 * 8" ), "n:16" );
	CHECK_EQ( Preprocess( "$x", LEXFL_NODOLLARPRECOMPILE ), "p:$ w:x" );

	// the text is short, the value is not
	for ( const char *text : { "$evalfloat( 1 / 8 )", "#evalfloat 1 / 8" } ) {
		idParser parser( text, strlen( text ), "eval" );
		idToken  token;

		CHECK( parser.ReadToken( &token ) );
		CHECK_EQ( token, "0.12" );
		CHECK_EQ( token.GetFloatValue(), 0.125f );
	}
}

// a source that is not fatal about it gets no token. The rest is for ASan
TEST( parser, ExpressionErrors ) {
	for ( const char *expression : { "defined", "defined(", "defined( A", "1 +",
			  "1 / 0", "1 % 0", "( 1", "1 )", "1 ++ 2", "! ", "1 : 2",
			  "1 ? 2 ? 3 : 4", "- - 1", "A", "\"text\"", "1 2", "1 ~ 2" } ) {
		CHECK_EQ( Preprocess( va( "#if %s\na\n#endif", expression ),
					  LEXFL_NOFATALERRORS ),
			"" );
	}

	idStr text = "#if 1";
	for ( int i = 0; i < 100; i++ ) {
		text += " + 1";
	}
	CHECK_EQ( Preprocess( text, LEXFL_NOFATALERRORS ), "" );
	CHECK_EQ(
		Preprocess( "#define TWO( a, b ) a b\nTWO( 1 2", LEXFL_NOFATALERRORS ),
		"" );
}

TEST( parser, Include ) {
	Test_WriteFile( "script/main.script",
		"#include \"part.script\"\n#include \"other/far.script\"\nmain VALUE" );
	Test_WriteFile( "script/part.script", "#define VALUE 5\npart __LINE__" );
	Test_WriteFile( "other/far.script", "far" );
	Test_WriteFile( "include/angle.script", "angle" );
	Test_WriteFile( "script/loop.script",
		"#include \"loop.script\"\n#include <angle.script>\nloop" );

	// next to the file first, then from the root
	idParser parser;
	CHECK( parser.LoadFile( "script/main.script" ) );
	parser.AddBuiltinDefines();
	CHECK_EQ( Tokens( parser ), "w:part n:2 w:far w:main n:5" );

	idParser loop;
	loop.SetIncludePath( "include" );
	CHECK( loop.LoadFile( "script/loop.script" ) );
	CHECK_EQ( Tokens( loop ), "w:angle w:loop" );
}

TEST( parser, ParserCalls ) {
	const char text[] = "-5 -1.5 1 { a b }\n{ \"c\" 1 }\nend of line\nx";
	idParser   parser( text, strlen( text ), "calls" );
	idToken    token;
	idStr      string;

	CHECK_EQ( parser.ParseInt(), -5 );
	CHECK_EQ( parser.ParseFloat(), -1.5f );
	CHECK( parser.ParseBool() );
	parser.ParseBracedSection( string );
	CHECK_EQ( string, "{a b } " );
	parser.ParseBracedSection( string );
	CHECK_EQ( string, "{\"c\" 1 } " );

	parser.SetMarker();
	CHECK_EQ( parser.ParseRestOfLine( string ), "" );
	CHECK( parser.ReadToken( &token ) && token == "end" );
	CHECK_EQ( parser.ParseRestOfLine( string ), "of line" );
	parser.GetStringFromMarker( string );
	CHECK_EQ( string, "end of line" );
	string.Clear();
	parser.GetStringFromMarker( string, true );
	CHECK_EQ( string, "endofline" );
	CHECK( parser.ReadToken( &token ) && token == "x" );
}
