// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

/*
==============================================================================

    Parser of map documents

    Reads what idMapFile reads and gives the numbers the same values, but it
    remembers where everything is. It doesn't share idLexer with it: that one
    has no columns, reports through common->Error and copies every token.

    What idMapFile would skip or guess is an error here. White space is
    everything up to a space and, as for idLexer, bytes above 127 outside of
    a string.

==============================================================================
*/

struct mapRange_t {
	size_t begin = 0;
	size_t end = 0;

	size_t Length() const { return end - begin; }
	std::string_view In( std::string_view text ) const {
		return text.substr( begin, Length() );
	}
};

// a token without the quotes it may have
std::string_view EditText_Unquoted( std::string_view token );

// a key and its value, both with the quotes they usually have
struct mapKey_t {
	mapRange_t key;
	mapRange_t value;
};

struct mapNumber_t {
	float      value;
	mapRange_t range;
};

enum mapPrimitiveType_t {
	MAP_BRUSH_QUAKE, // without a keyword. Points, no texture matrix
	MAP_BRUSH_DEF,   // three points for a plane
	MAP_BRUSH_DEF2,  // a plane
	MAP_BRUSH_DEF3,  // the same
	MAP_PATCH_DEF2,
	MAP_PATCH_DEF3 // with numbers of subdivisions
};

struct mapFace_t {
	mapRange_t                 range; // up to the material
	std::array<mapNumber_t, 9> place; // a plane or three points
	std::array<mapNumber_t, 6> matrix;
	mapRange_t                 material;
};

// all that is inside of a brush or a patch
struct mapPrimitiveBody_t {
	mapPrimitiveType_t    type;
	std::vector<mapKey_t> keys;

	// brushes
	std::vector<mapFace_t> faces;

	// patches: width times height points in the order of the file, each of
	// them x, y, z, s, t
	mapRange_t               material;
	std::vector<mapNumber_t> info;
	std::vector<mapNumber_t> points;
	int                      width;
	int                      height;

	bool IsPatch() const { return type >= MAP_PATCH_DEF2; }
	bool HasPoints() const { return type <= MAP_BRUSH_DEF; }
	bool HasMatrix() const { return type != MAP_BRUSH_QUAKE; }
};

struct mapPrimitive_t {
	mapRange_t         range; // with the braces
	mapPrimitiveType_t type;
};

struct mapEntity_t {
	mapRange_t range; // with the braces

	// from the start of the entity
	std::vector<mapKey_t>       keys;
	std::vector<mapPrimitive_t> primitives;
};

// Knows parts of a text from before a change. Offsets are those of the text
class idEditMapCache {
public:
	virtual ~idEditMapCache() = default;

	// what starts at the offset, or nullptr. Asked for with growing offsets
	virtual const mapEntity_t *EntityAt( size_t offset ) = 0;
	virtual const mapPrimitive_t *PrimitiveAt( size_t offset ) = 0;
};

class idEditMapParser {
public:
	explicit idEditMapParser(
		std::string_view text, idEditMapCache *cache = nullptr )
		: text( text ), cache( cache ) {}

	// False if the text is damaged, then there is an error and its offset

	bool ParseMap( float &version, std::vector<mapEntity_t> &entities );
	// a text with one primitive and nothing else
	bool ParsePrimitive( mapPrimitive_t &primitive, mapPrimitiveBody_t &body );

	const std::string &Error() const { return error; }
	size_t ErrorOffset() const { return errorOffset; }

private:
	enum tokenType_t {
		TOKEN_END,
		TOKEN_STRING, // in quotes
		TOKEN_NAME,
		TOKEN_NUMBER,
		TOKEN_SIGN // one character
	};

	std::string_view text;
	idEditMapCache  *cache;
	size_t           position = 0;

	// the token at hand
	tokenType_t type = TOKEN_END;
	mapRange_t  token;
	double      number = 0.0; // if it is one
	bool        firstOnLine = false;

	std::string error;
	size_t      errorOffset = 0;

	bool Fail( std::string message );
	bool FailAtToken( const char *expected );

	bool SkipSpace();
	bool IsNumberPart( size_t offset ) const;
	bool Next();
	bool IsSign( char sign ) const {
		return type == TOKEN_SIGN && text[token.begin] == sign;
	}
	bool Expect( char sign );
	bool ParseNumber( mapNumber_t &number );
	bool ParseNumbers( mapNumber_t *numbers, int count );
	bool ParseMaterial( mapRange_t &material );
	bool ParseKey( mapKey_t &key, bool quoted );

	bool ParseEntity( mapEntity_t &entity );
	bool ParseBody( mapPrimitive_t &primitive, mapPrimitiveBody_t &body );
	bool ParseBrush( mapPrimitiveBody_t &body );
	bool ParsePatch( mapPrimitiveBody_t &body );

	mapPrimitiveBody_t scratch;
};
