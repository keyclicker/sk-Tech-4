// SPDX-License-Identifier: GPL-3.0-or-later

#include <limits>
#include <random>

#include "../../edit/precompiled.h"

#include "../../idlib/Json.h"
#include "../Test.h"

// a JSON that has to be valid
static idJson Parse( std::string_view text ) {
	const std::expected<idJson, jsonError_t> json = idJson::Parse( text );

	CHECK( json.has_value() );
	return json.value_or( idJson() );
}

// what a text becomes after reading and writing
static std::string Rewrite( std::string_view text ) {
	return Parse( text ).Write();
}

// a JSON that has to be refused, returns the line of the error
static int ErrorLine( std::string_view text ) {
	const std::expected<idJson, jsonError_t> json = idJson::Parse( text );

	if ( json.has_value() ) {
		idTest::Fail( __FILE__, __LINE__, std::string( text ).c_str() );
		return 0;
	}
	CHECK( !json.error().message.empty() );
	return json.error().line;
}

TEST( json, values ) {
	CHECK( Parse( "null" ).IsNull() );
	CHECK( Parse( " true " ).GetBool() );
	CHECK( !Parse( "false" ).GetBool() );
	CHECK_EQ( Parse( "-12.5e1" ).GetNumber(), -125.0 );
	CHECK_EQ( Parse( "\"a\"" ).GetUTF8().c_str(), "a" );
	CHECK_EQ( Parse( "[1, 2, [3]]" ).GetArray().size(), 3 );

	const idJson object = Parse( R"({ "b": 1, "a": { "c": [] } })" );
	CHECK_EQ( object.Find( "b" )->GetNumber(), 1.0 );
	CHECK( object.Find( "a" )->Find( "c" )->IsArray() );
	CHECK( !object.Find( "c" ) );
}

TEST( json, write ) {
	// the order of members stays
	const char *text = R"({"b":[1,null,true],"a":{},"c":"x"})";
	CHECK_EQ( Rewrite( text ).c_str(), text );

	idJson json =
		idJson::Object( { { "origin", idVec3( 0.1f, -64, 1e-7f ) } } );
	json.Set( "name", "light_1" );
	json.Set( "origin", idVec3( 1, 2, 3 ) );
	CHECK_EQ( json.Write().c_str(), R"({"origin":[1,2,3],"name":"light_1"})" );

	const idJson nested = Parse( R"({"a":[1,{"b":2}],"c":[],"d":{}})" );
	CHECK_EQ( nested.Write( true ).c_str(),
		"{\n\t\"a\": [\n\t\t1,\n\t\t{\n\t\t\t\"b\": 2\n\t\t}\n\t],\n"
		"\t\"c\": [],\n\t\"d\": {}\n}" );
	CHECK( Parse( nested.Write( true ) ) == nested );
}

TEST( json, numbers ) {
	CHECK_EQ( idJson( 0.1f ).Write().c_str(), "0.1" );
	CHECK_EQ( idJson( 0.1 ).Write().c_str(), "0.1" );
	CHECK_EQ( idJson( 100000 ).Write().c_str(), "100000" );
	CHECK_EQ(
		idJson( 9007199254740991LL ).Write().c_str(), "9007199254740991" );
	CHECK_EQ( idJson( -0.0 ).Write().c_str(), "-0" );
	CHECK_EQ( idJson( 1e300 ).Write().c_str(), "1e+300" );
	CHECK_EQ( idJson( 0.0001 ).Write().c_str(), "0.0001" );
	CHECK_EQ( idJson( std::numeric_limits<double>::infinity() ).Write().c_str(),
		"null" );

	for ( const char *text : { "01", "-", "+1", ".5", "1.", "1e", "0x10",
			  "1e999", "NaN", "Infinity", "1 2" } ) {
		CHECK_EQ( ErrorLine( text ), 1 );
	}

	// every float and double comes back with the same bits
	std::mt19937_64 random( 1 );
	for ( int i = 0; i < 20000; i++ ) {
		const double d = std::bit_cast<double>( random() );
		if ( std::isfinite( d ) && std::fabs( d ) > 1e-300 ) {
			CHECK( Parse( idJson( d ).Write() ).GetNumber() == d );
		}

		const float f = std::bit_cast<float>( (unsigned int)random() );
		if ( std::isfinite( f ) ) {
			CHECK( (float)Parse( idJson( f ).Write() ).GetNumber() == f );
		}
	}
}

TEST( json, text ) {
	// Latin-1 inside, UTF-8 outside
	CHECK_EQ( idJson( "caf\xe9" ).Write().c_str(), "\"caf\xc3\xa9\"" );
	CHECK_EQ( Parse( "\"caf\xc3\xa9\"" ).GetText()->c_str(), "caf\xe9" );
	CHECK_EQ( Parse( R"("caf\u00e9")" ).GetText()->c_str(), "caf\xe9" );

	// a path has characters that the engine lacks
	const idJson path = idJson::FromUTF8( "/\xd1\x97/\xf0\x9f\x98\x80" );
	CHECK_EQ( path.GetUTF8().c_str(), "/\xd1\x97/\xf0\x9f\x98\x80" );
	CHECK( !path.GetText() );
	CHECK( Parse( path.Write() ) == path );
	CHECK( Parse( R"("/\u0457/\ud83d\ude00")" ) == path );
	CHECK_EQ(
		idJson::FromUTF8( "\xe9\xc3" ).GetUTF8().c_str(), "\xc3\xa9\xc3\x83" );

	CHECK_EQ( Rewrite( R"("\"\\\/\b\f\n\r\t\u0001")" ).c_str(),
		R"("\"\\/\u0008\u000c\n\r\t\u0001")" );
	CHECK_EQ( Parse( R"("a\u0000b")" ).GetUTF8().size(), 3 );

	for ( const char *text :
		{ "\"", "\"\\", "\"\\x\"", "\"\\u12\"", "\"\\ud83d\"",
			"\"\\ud83d\\u0041\"", "\"\\ude00\"", "\"a\tb\"", "\"\xe9\"",
			"\"\xc0\x80\"", "\"\xed\xa0\x80\"", "\"\xf4\x90\x80\x80\"" } ) {
		CHECK_EQ( ErrorLine( text ), 1 );
	}
}

TEST( json, errors ) {
	CHECK_EQ( ErrorLine( "" ), 1 );
	CHECK_EQ( ErrorLine( "{\n\"a\": 1,\n}" ), 3 );
	CHECK_EQ( ErrorLine( "{\n\"a\" 1 }" ), 2 );
	CHECK_EQ( ErrorLine( "{ \"a\": 1,\n\"a\": 2 }" ), 2 );
	CHECK_EQ( ErrorLine( "[1,]" ), 1 );
	CHECK_EQ( ErrorLine( "[1\n\n2]" ), 3 );
	CHECK_EQ( ErrorLine( "[]\n[]" ), 2 );
	CHECK_EQ( ErrorLine( "// no\n1" ), 1 );
	CHECK_EQ( ErrorLine( "nul" ), 1 );
	CHECK_EQ( ErrorLine( std::string( 100000, '[' ) ), 1 );
}

/*
================
Cut and damaged text ends in an error or in a value that can be written, and
never outside of the text
================
*/
TEST( json, damage ) {
	const std::string text = R"({ "name": "caf\u00e9 \ud83d\ude00", "n": [
		-1.5e-3, 0, true, null, {} ], "deep": [[[["x"]]]], "caf)"
							 "\xc3\xa9\": \"\xf0\x9f\x98\x80\" }";
	const idJson      whole = Parse( text );

	for ( size_t length = 0; length < text.size(); length++ ) {
		// a copy of its own size, for the sanitizer
		const std::vector<char> cut( text.begin(), text.begin() + length );
		CHECK( !idJson::Parse( { cut.data(), cut.size() } ) );
	}

	std::mt19937 random( 1 );
	for ( int i = 0; i < 20000; i++ ) {
		std::vector<char> damaged( text.begin(), text.end() );
		for ( unsigned int j = 0; j <= random() % 3; j++ ) {
			damaged[random() % damaged.size()] = static_cast<char>( random() );
		}

		const auto json = idJson::Parse( { damaged.data(), damaged.size() } );
		if ( json ) {
			CHECK( Parse( json->Write() ) == *json );
		}
	}
	CHECK( Parse( whole.Write() ) == whole );
}
