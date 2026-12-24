// SPDX-License-Identifier: GPL-3.0-or-later

// before the macros of Str.h
#include <charconv>
#include <cmath>

#include "precompiled.h"

#include "Json.h"

/*
==============================================================================

    Text

==============================================================================
*/

// marks what is no character
static constexpr char32_t NO_CHARACTER = 0xffffffff;

/*
================
AppendUTF8
================
*/
static void AppendUTF8( std::string &out, char32_t c ) {
	if ( c < 0x80 ) {
		out += static_cast<char>( c );
		return;
	}

	const int following = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
	const int marks[] = { 0, 0xc0, 0xe0, 0xf0 };

	out += static_cast<char>( marks[following] | c >> 6 * following );
	for ( int i = following - 1; i >= 0; i-- ) {
		out += static_cast<char>( 0x80 | ( c >> 6 * i & 0x3f ) );
	}
}

/*
================
ReadUTF8

Take a character from the front of the text, NO_CHARACTER and no change if
the text doesn't begin with one
================
*/
static char32_t ReadUTF8( std::string_view &text ) {
	const auto     byteAt = [&]( size_t i ) { return (unsigned char)text[i]; };
	const int      first = byteAt( 0 );
	const size_t   length = first < 0x80 ? 1
		  : first < 0xc2                 ? 0
		  : first < 0xe0                 ? 2
		  : first < 0xf0                 ? 3
		  : first < 0xf5                 ? 4
										 : 0;
	const char32_t smallest[] = { 0, 0, 0x80, 0x800, 0x10000 };

	if ( length == 0 || length > text.size() ) {
		return NO_CHARACTER;
	}

	char32_t c = length == 1 ? first : first & ( 0x7f >> length );
	for ( size_t i = 1; i < length; i++ ) {
		if ( ( byteAt( i ) & 0xc0 ) != 0x80 ) {
			return NO_CHARACTER;
		}
		c = c << 6 | ( byteAt( i ) & 0x3f );
	}

	const bool isSurrogate = c >= 0xd800 && c < 0xe000;
	if ( c < smallest[length] || c > 0x10ffff || isSurrogate ) {
		return NO_CHARACTER;
	}

	text.remove_prefix( length );
	return c;
}

std::string Latin1ToUTF8( std::string_view text ) {
	std::string out;

	out.reserve( text.size() );
	for ( const char c : text ) {
		AppendUTF8( out, static_cast<unsigned char>( c ) );
	}
	return out;
}

std::optional<std::string> UTF8ToLatin1( std::string_view text ) {
	std::string out;

	out.reserve( text.size() );
	while ( !text.empty() ) {
		const char32_t c = ReadUTF8( text );
		if ( c > 0xff ) {
			return std::nullopt;
		}
		out += static_cast<char>( c );
	}
	return out;
}

/*
==============================================================================

    Values

==============================================================================
*/

/*
================
idJson::idJson
================
*/
idJson::idJson( float number ) : value( static_cast<double>( number ) ) {
	if ( !std::isfinite( number ) ) {
		return;
	}

	// the decimal number that is meant, as a double
	char       digits[64];
	double     decimal = 0.0;
	const auto end = std::to_chars( digits, std::end( digits ), number ).ptr;

	std::from_chars( digits, end, decimal );
	value = decimal;
}

idJson::idJson( const idVec3 &vector )
	: idJson( Array( { vector.x, vector.y, vector.z } ) ) {}

idJson::idJson( std::string_view text ) : value( Latin1ToUTF8( text ) ) {}

/*
================
idJson::FromUTF8
================
*/
idJson idJson::FromUTF8( std::string_view text ) {
	std::string out;

	out.reserve( text.size() );
	while ( !text.empty() ) {
		char32_t c = ReadUTF8( text );
		if ( c == NO_CHARACTER ) {
			c = static_cast<unsigned char>( text.front() );
			text.remove_prefix( 1 );
		}
		AppendUTF8( out, c );
	}

	idJson json;
	json.value = std::move( out );
	return json;
}

idJson idJson::Array( array_t elements ) {
	idJson json;
	json.value = std::move( elements );
	return json;
}

idJson idJson::Object( std::initializer_list<member_t> members ) {
	idJson json;
	json.value = object_t( members );
	return json;
}

/*
================
idJson::TypeName
================
*/
const char *idJson::TypeName() const {
	const char *names[] = { "null", "bool", "number", "string", "array",
		"object" };
	return names[value.index()];
}

std::optional<std::string> idJson::GetText() const {
	return UTF8ToLatin1( GetUTF8() );
}

/*
================
idJson::Find
================
*/
const idJson *idJson::Find( std::string_view name ) const {
	const object_t &members = GetObject();
	const auto      found =
		std::ranges::find( members, name, &idJson::member_t::name );

	return found == members.end() ? nullptr : &found->value;
}

/*
================
idJson::Set

Replaces a member that is there already
================
*/
void idJson::Set( std::string_view name, idJson member ) {
	object_t  &members = std::get<object_t>( value );
	const auto found =
		std::ranges::find( members, name, &idJson::member_t::name );

	if ( found == members.end() ) {
		members.push_back( { std::string( name ), std::move( member ) } );
	} else {
		found->value = std::move( member );
	}
}

void idJson::Append( idJson element ) {
	std::get<array_t>( value ).push_back( std::move( element ) );
}

bool operator==( const idJson &a, const idJson &b ) {
	return a.value == b.value;
}

/*
==============================================================================

    Writing

==============================================================================
*/

/*
================
WriteNumber
================
*/
static void WriteNumber( std::string &out, double number ) {
	// JSON has no word for these
	if ( !std::isfinite( number ) ) {
		out += "null";
		return;
	}

	// 100000 and 0.0001 read better than 1e+05 and 1e-04
	const double size = std::fabs( number );
	const bool   isPlain = size == 0.0 || ( size >= 1e-6 && size < 1e21 );
	const auto   format =
        isPlain ? std::chars_format::fixed : std::chars_format::scientific;

	char digits[64];
	out.append( digits,
		std::to_chars( digits, std::end( digits ), number, format ).ptr );
}

/*
================
WriteString
================
*/
static void WriteString( std::string &out, std::string_view text ) {
	out += '"';
	for ( const char c : text ) {
		switch ( c ) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if ( static_cast<unsigned char>( c ) < 0x20 || c == 0x7f ) {
					out += va( "\\u%04x", c );
				} else {
					out += c;
				}
				break;
		}
	}
	out += '"';
}

/*
================
idJson::WriteTo
================
*/
void idJson::WriteTo( std::string &out, bool indented, int depth ) const {
	const auto newLine = [&]( int tabs ) {
		if ( indented ) {
			out += '\n';
			out.append( tabs, '\t' );
		}
	};

	if ( IsNull() ) {
		out += "null";
	} else if ( IsBool() ) {
		out += GetBool() ? "true" : "false";
	} else if ( IsNumber() ) {
		WriteNumber( out, GetNumber() );
	} else if ( IsString() ) {
		WriteString( out, GetUTF8() );
	} else if ( IsArray() ) {
		const char *separator = "";

		out += '[';
		for ( const idJson &element : GetArray() ) {
			out += separator;
			newLine( depth + 1 );
			element.WriteTo( out, indented, depth + 1 );
			separator = ",";
		}
		if ( !GetArray().empty() ) {
			newLine( depth );
		}
		out += ']';
	} else {
		const char *separator = "";

		out += '{';
		for ( const member_t &member : GetObject() ) {
			out += separator;
			newLine( depth + 1 );
			WriteString( out, member.name );
			out += indented ? ": " : ":";
			member.value.WriteTo( out, indented, depth + 1 );
			separator = ",";
		}
		if ( !GetObject().empty() ) {
			newLine( depth );
		}
		out += '}';
	}
}

std::string idJson::Write( bool indented ) const {
	std::string out;

	WriteTo( out, indented, 0 );
	return out;
}

/*
==============================================================================

    Reading

    Strictly RFC 8259: no comments, no comma before a bracket. A name that
    an object has twice is an error too, one of the two would be lost.

==============================================================================
*/

class idJsonParser {
public:
	explicit idJsonParser( std::string_view text ) : text( text ) {}

	std::expected<idJson, jsonError_t> Parse();

private:
	template<class type>
	using parsed_t = std::expected<type, jsonError_t>;

	// deeper than any data, and the stack takes it
	static constexpr int MAX_DEPTH = 200;

	std::string_view text;
	size_t           position = 0;
	int              depth = 0;

	char Peek() const { return position < text.size() ? text[position] : 0; }
	void SkipSpace();
	bool Skip( char c );
	void SkipDigits();
	std::unexpected<jsonError_t> Error( std::string message ) const;

	parsed_t<idJson> ParseValue();
	parsed_t<idJson> ParseWord();
	parsed_t<idJson> ParseNumber();
	parsed_t<idJson> ParseArray();
	parsed_t<idJson> ParseObject();
	parsed_t<std::string> ParseString();
	parsed_t<char32_t> ParseEscape();
	parsed_t<char32_t> ParseHex();
};

void idJsonParser::SkipSpace() {
	position =
		Min( text.find_first_not_of( " \t\r\n", position ), text.size() );
}

bool idJsonParser::Skip( char c ) {
	if ( Peek() != c || position == text.size() ) {
		return false;
	}
	position++;
	return true;
}

void idJsonParser::SkipDigits() {
	position =
		Min( text.find_first_not_of( "0123456789", position ), text.size() );
}

/*
================
idJsonParser::Error

At the place where the parser is
================
*/
std::unexpected<jsonError_t> idJsonParser::Error( std::string message ) const {
	const std::string_view before = text.substr( 0, position );
	const int              line = 1 + (int)std::ranges::count( before, '\n' );

	return std::unexpected( jsonError_t{ std::move( message ), line } );
}

/*
================
idJsonParser::Parse
================
*/
std::expected<idJson, jsonError_t> idJsonParser::Parse() {
	parsed_t<idJson> json = ParseValue();
	if ( !json ) {
		return json;
	}

	SkipSpace();
	if ( position < text.size() ) {
		return Error( "text after the end of the value" );
	}
	return json;
}

/*
================
idJsonParser::ParseValue
================
*/
idJsonParser::parsed_t<idJson> idJsonParser::ParseValue() {
	SkipSpace();
	if ( position == text.size() ) {
		return Error( "a value is missing at the end of the text" );
	}

	const char c = Peek();

	if ( c == '{' || c == '[' ) {
		if ( depth == MAX_DEPTH ) {
			return Error( "too many brackets in brackets" );
		}

		depth++;
		parsed_t<idJson> json = c == '{' ? ParseObject() : ParseArray();
		depth--;
		return json;
	}

	if ( c == '"' ) {
		return ParseString().transform( []( const std::string &text ) {
			return idJson::FromUTF8( text );
		} );
	}
	if ( c == '-' || ( c >= '0' && c <= '9' ) ) {
		return ParseNumber();
	}
	return ParseWord();
}

/*
================
idJsonParser::ParseWord
================
*/
idJsonParser::parsed_t<idJson> idJsonParser::ParseWord() {
	const std::pair<std::string_view, idJson> words[] = {
		{ "null", idJson() },
		{ "true", true },
		{ "false", false },
	};

	for ( const auto &[word, json] : words ) {
		if ( text.substr( position ).starts_with( word ) ) {
			position += word.size();
			return json;
		}
	}
	return Error( "not the beginning of a value" );
}

/*
================
idJsonParser::ParseNumber

from_chars takes more than JSON does, so the form is checked here
================
*/
idJsonParser::parsed_t<idJson> idJsonParser::ParseNumber() {
	const size_t start = position;

	const auto parseDigits = [&] {
		const size_t first = position;
		SkipDigits();
		return position > first;
	};

	Skip( '-' );
	const bool   startsWithZero = Peek() == '0';
	const size_t first = position;
	bool         valid = parseDigits();
	valid = valid && ( !startsWithZero || position == first + 1 );

	if ( valid && Skip( '.' ) ) {
		valid = parseDigits();
	}
	if ( valid && ( Skip( 'e' ) || Skip( 'E' ) ) ) {
		if ( !Skip( '-' ) ) {
			Skip( '+' );
		}
		valid = parseDigits();
	}
	if ( !valid ) {
		return Error( "not a number" );
	}

	double     number = 0.0;
	const auto end = text.data() + position;
	if ( std::from_chars( text.data() + start, end, number ).ec
		!= std::errc() ) {
		return Error( "a number out of range" );
	}
	return number;
}

/*
================
idJsonParser::ParseHex

The four digits of \u
================
*/
idJsonParser::parsed_t<char32_t> idJsonParser::ParseHex() {
	const std::string_view digits = text.substr( position, 4 );
	unsigned int           value = 0;

	const char *first = digits.data();
	const char *end = first + digits.size();
	const auto  read = std::from_chars( first, end, value, 16 );
	if ( digits.size() != 4 || read.ptr != end || read.ec != std::errc() ) {
		return Error( "four hexadecimal digits have to follow \\u" );
	}

	position += 4;
	return value;
}

/*
================
idJsonParser::ParseEscape

What follows a backslash
================
*/
idJsonParser::parsed_t<char32_t> idJsonParser::ParseEscape() {
	const std::pair<char, char32_t> escapes[] = {
		{ '"', '"' },
		{ '\\', '\\' },
		{ '/', '/' },
		{ 'b', '\b' },
		{ 'f', '\f' },
		{ 'n', '\n' },
		{ 'r', '\r' },
		{ 't', '\t' },
	};

	for ( const auto &[name, c] : escapes ) {
		if ( Skip( name ) ) {
			return c;
		}
	}

	if ( !Skip( 'u' ) ) {
		return Error( "unknown escape in a string" );
	}

	const parsed_t<char32_t> first = ParseHex();
	if ( !first || *first < 0xd800 || *first >= 0xe000 ) {
		return first;
	}

	// a character beyond 0xffff is a pair of these
	if ( *first >= 0xdc00 || !Skip( '\\' ) || !Skip( 'u' ) ) {
		return Error( "half a surrogate pair" );
	}
	const parsed_t<char32_t> second = ParseHex();
	if ( !second ) {
		return second;
	}
	if ( *second < 0xdc00 || *second >= 0xe000 ) {
		return Error( "half a surrogate pair" );
	}
	return 0x10000 + ( ( *first - 0xd800 ) << 10 ) + ( *second - 0xdc00 );
}

/*
================
idJsonParser::ParseString
================
*/
idJsonParser::parsed_t<std::string> idJsonParser::ParseString() {
	std::string out;

	Skip( '"' );
	while ( !Skip( '"' ) ) {
		if ( position == text.size() ) {
			return Error( "a string without its end" );
		}

		if ( Skip( '\\' ) ) {
			const parsed_t<char32_t> c = ParseEscape();
			if ( !c ) {
				return std::unexpected( c.error() );
			}
			AppendUTF8( out, *c );
			continue;
		}

		std::string_view rest = text.substr( position );
		const char32_t   c = ReadUTF8( rest );
		if ( c == NO_CHARACTER ) {
			return Error( "a string is not UTF-8" );
		}
		if ( c < 0x20 ) {
			return Error( "a control character in a string, write it as \\n, "
						  "\\t or \\u" );
		}
		AppendUTF8( out, c );
		position = text.size() - rest.size();
	}
	return out;
}

/*
================
idJsonParser::ParseArray
================
*/
idJsonParser::parsed_t<idJson> idJsonParser::ParseArray() {
	idJson::array_t elements;

	Skip( '[' );
	SkipSpace();
	if ( Skip( ']' ) ) {
		return idJson::Array();
	}

	while ( true ) {
		parsed_t<idJson> element = ParseValue();
		if ( !element ) {
			return element;
		}
		elements.push_back( *std::move( element ) );

		SkipSpace();
		if ( Skip( ']' ) ) {
			return idJson::Array( std::move( elements ) );
		}
		if ( !Skip( ',' ) ) {
			return Error( "an array goes on with , or ends with ]" );
		}
	}
}

/*
================
idJsonParser::ParseObject
================
*/
idJsonParser::parsed_t<idJson> idJsonParser::ParseObject() {
	idJson object = idJson::Object();

	Skip( '{' );
	SkipSpace();
	if ( Skip( '}' ) ) {
		return object;
	}

	while ( true ) {
		SkipSpace();
		if ( Peek() != '"' ) {
			return Error( "a member of an object begins with its name in \"" );
		}
		const parsed_t<std::string> name = ParseString();
		if ( !name ) {
			return std::unexpected( name.error() );
		}
		if ( object.Find( *name ) ) {
			return Error( "\"" + *name + "\" is there twice" );
		}

		SkipSpace();
		if ( !Skip( ':' ) ) {
			return Error( "a : is missing after \"" + *name + "\"" );
		}

		parsed_t<idJson> value = ParseValue();
		if ( !value ) {
			return value;
		}
		object.Set( *name, *std::move( value ) );

		SkipSpace();
		if ( Skip( '}' ) ) {
			return object;
		}
		if ( !Skip( ',' ) ) {
			return Error( "an object goes on with , or ends with }" );
		}
	}
}

std::expected<idJson, jsonError_t> idJson::Parse( std::string_view text ) {
	return idJsonParser( text ).Parse();
}
