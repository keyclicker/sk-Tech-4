// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <concepts>
#include <expected>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/*
==============================================================================

    JSON

    What operations take and give. A value is null, a bool, a number, a
    string, an array or an object, and is copied like any other value.

    JSON is UTF-8 and the engine is Latin-1 (decision 39). This class is the
    border: a string made of engine text is translated, and GetText gives
    engine text back. Paths of the OS are not engine text, they go through
    FromUTF8 and GetUTF8.

==============================================================================
*/

// why a text is no JSON
struct jsonError_t {
	std::string message;
	int         line = 0;
};

// A member of an object. A template can wait until idJson is complete
template<class json_t>
struct jsonMember_t {
	std::string name; // UTF-8
	json_t      value;

	friend bool operator==(
		const jsonMember_t &, const jsonMember_t & ) = default;
};

class idJson {
public:
	using member_t = jsonMember_t<idJson>;
	using array_t = std::vector<idJson>;
	using object_t = std::vector<member_t>; // in the order of the text

	idJson() = default; // null
	idJson( std::same_as<bool> auto value ) : value( value ) {}
	idJson( std::integral auto number )
		requires( !std::same_as<decltype( number ), bool> )
		: value( static_cast<double>( number ) ) {}
	idJson( double number ) : value( number ) {}
	idJson( float number ); // 0.1f is 0.1, not 0.10000000149011612
	idJson( const idVec3 &vector );

	// engine text
	idJson( std::string_view text );
	idJson( const char *text ) : idJson( std::string_view( text ) ) {}
	idJson( const std::string &text ) : idJson( std::string_view( text ) ) {}
	idJson( const idStr &text ) : idJson( std::string_view( text.c_str() ) ) {}

	// text of the OS, where a byte that is no UTF-8 is taken as Latin-1
	static idJson FromUTF8( std::string_view text );

	static idJson Array( array_t elements = {} );
	static idJson Object( std::initializer_list<member_t> members = {} );

	bool IsNull() const { return Is<std::monostate>(); }
	bool IsBool() const { return Is<bool>(); }
	bool IsNumber() const { return Is<double>(); }
	bool IsString() const { return Is<std::string>(); }
	bool IsArray() const { return Is<array_t>(); }
	bool IsObject() const { return Is<object_t>(); }
	const char *TypeName() const;

	// The value of the type asked for. A value of another type throws, look
	// before you ask
	bool GetBool() const { return std::get<bool>( value ); }
	double GetNumber() const { return std::get<double>( value ); }
	const std::string &GetUTF8() const {
		return std::get<std::string>( value );
	}
	const array_t &GetArray() const { return std::get<array_t>( value ); }
	const object_t &GetObject() const { return std::get<object_t>( value ); }

	// engine text, nothing if Latin-1 lacks a character of it
	std::optional<std::string> GetText() const;

	// the member of an object, null if there is none
	const idJson *Find( std::string_view name ) const;

	void Set( std::string_view name, idJson member );
	void Append( idJson element );

	// One line, or indented for a person. Numbers have as many digits as it
	// takes to read the same bits back
	std::string Write( bool indented = false ) const;

	static std::expected<idJson, jsonError_t> Parse( std::string_view text );

	friend bool operator==( const idJson &a, const idJson &b );

private:
	std::variant<std::monostate, bool, double, std::string, array_t, object_t>
		value;

	template<class type>
	bool Is() const {
		return std::holds_alternative<type>( value );
	}

	void WriteTo( std::string &out, bool indented, int depth ) const;
};

// The bytes of a Latin-1 text as UTF-8, and the other way: nothing if it has
// a character that Latin-1 lacks, or is no UTF-8
std::string Latin1ToUTF8( std::string_view text );
std::optional<std::string> UTF8ToLatin1( std::string_view text );
