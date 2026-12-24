// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditMapParser.h"
#include "EditReferences.h"

/*
==============================================================================

    Tokens

==============================================================================
*/

static bool IsDigit( char c ) {
	return c >= '0' && c <= '9';
}

static bool IsNameStart( char c ) {
	return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || c == '_'
		|| c == '/' || c == '\\' || c == '.';
}

// materials without quotes are paths
static bool IsNamePart( char c ) {
	return IsNameStart( c ) || IsDigit( c ) || c == ':';
}

static bool IsSpace( char c ) {
	const auto value = static_cast<unsigned char>( c );
	return value <= ' ' || value > 127;
}

bool idEditMapParser::Fail( std::string message ) {
	error = std::move( message );
	errorOffset = token.begin;
	return false;
}

bool idEditMapParser::FailAtToken( const char *expected ) {
	std::string found = "the end of the text";

	if ( type != TOKEN_END ) {
		found = "\"" + std::string( token.In( text ).substr( 0, 40 ) ) + "\"";
	}
	return Fail( std::string( "expected " ) + expected + ", found " + found );
}

/*
================
EditText_Unquoted
================
*/
std::string_view EditText_Unquoted( std::string_view token ) {
	return token.starts_with( '"' ) ? token.substr( 1, token.size() - 2 )
									: token;
}

/*
================
idEditMapParser::SkipSpace

White space and comments. Remembers if a line has ended
================
*/
bool idEditMapParser::SkipSpace() {
	firstOnLine = false;

	while ( position < text.size() ) {
		const char c = text[position];

		if ( IsSpace( c ) ) {
			// idLexer takes it for the end of the file
			if ( c == '\0' ) {
				token = { position, position + 1 };
				return Fail( "there is a zero byte in the text" );
			}
			firstOnLine |= c == '\n';
			position++;
			continue;
		}

		const std::string_view start = text.substr( position, 2 );
		if ( start == "//" ) {
			position = std::min( text.find( '\n', position ), text.size() );
		} else if ( start == "/*" ) {
			// for idLexer /*/ is a whole comment
			const size_t end = text.find( "*/", position + 1 );

			if ( end == std::string_view::npos ) {
				token = { position, position + 2 };
				return Fail( "a comment has no end" );
			}
			firstOnLine |=
				text.substr( position, end - position ).contains( '\n' );
			position = end + 2;
		} else {
			break;
		}
	}
	return true;
}

/*
================
ReadDecimal

The arithmetic of idToken::NumberValue, or the last bit would not always be
the one the engine has. False if there is more in it than a decimal number
================
*/
static bool ReadDecimal( std::string_view digits, double &value ) {
	size_t i = 0;

	// idLexer reads 010 as an octal number, and 0x and 0b. 0e is two tokens
	if ( digits.size() > 1 && digits[0] == '0' && digits[1] != '.' ) {
		return false;
	}

	value = 0.0;
	for ( ; i < digits.size() && IsDigit( digits[i] ); i++ ) {
		value = value * 10.0 + ( digits[i] - '0' );
	}
	if ( i < digits.size() && digits[i] == '.' ) {
		double place = 0.1;

		for ( i++; i < digits.size() && IsDigit( digits[i] ); i++ ) {
			value = value + ( digits[i] - '0' ) * place;
			place *= 0.1;
		}
	}
	if ( i < digits.size() && digits[i] == 'e' ) {
		i++;
		const bool negative = i < digits.size() && digits[i] == '-';
		if ( i < digits.size() && ( digits[i] == '-' || digits[i] == '+' ) ) {
			i++;
		}

		// far beyond what a float can be, and no endless loop
		int exponent = 0;
		for ( ; i < digits.size() && IsDigit( digits[i] ); i++ ) {
			exponent = std::min( exponent * 10 + ( digits[i] - '0' ), 400 );
		}

		double power = 1.0;
		for ( int j = 0; j < exponent; j++ ) {
			power *= 10.0;
		}
		value = negative ? value / power : value * power;
	}
	return i == digits.size();
}

// all that hangs on a number, whether it belongs there or not
bool idEditMapParser::IsNumberPart( size_t offset ) const {
	const char c = text[offset];

	return IsDigit( c ) || ( IsNameStart( c ) && c != '/' && c != '\\' )
		|| c == '#' || ( ( c == '-' || c == '+' ) && text[offset - 1] == 'e' );
}

bool idEditMapParser::Next() {
	if ( !SkipSpace() ) {
		return false;
	}

	token = { position, position };
	if ( position == text.size() ) {
		type = TOKEN_END;
		return true;
	}

	const char c = text[position];
	const char next = position + 1 < text.size() ? text[position + 1] : '\0';

	if ( c == '"' ) {
		const size_t end = text.find_first_of( "\"\n", position + 1 );

		if ( end == std::string_view::npos || text[end] == '\n' ) {
			return Fail( "a string has no end" );
		}
		if ( text.substr( position, end - position ).contains( '\0' ) ) {
			return Fail( "there is a zero byte in a string" );
		}
		type = TOKEN_STRING;
		position = end + 1;
	} else if ( IsDigit( c ) || ( c == '.' && IsDigit( next ) ) ) {
		type = TOKEN_NUMBER;
		while ( position < text.size() && IsNumberPart( position ) ) {
			position++;
		}
		token.end = position;

		// idLexer would make two tokens of 5x, and an octal number of 010
		if ( !ReadDecimal( token.In( text ), number ) ) {
			return FailAtToken( "a decimal number" );
		}
	} else if ( IsNameStart( c ) ) {
		type = TOKEN_NAME;
		while ( position < text.size() && IsNamePart( text[position] ) ) {
			position++;
		}
	} else {
		type = TOKEN_SIGN;
		position++;
	}

	token.end = position;
	return true;
}

bool idEditMapParser::Expect( char sign ) {
	if ( !Next() ) {
		return false;
	}
	if ( !IsSign( sign ) ) {
		const char expected[] = { '"', sign, '"', '\0' };
		return FailAtToken( expected );
	}
	return true;
}

bool idEditMapParser::ParseNumber( mapNumber_t &result ) {
	if ( !Next() ) {
		return false;
	}

	const size_t begin = token.begin;
	const bool   negative = IsSign( '-' );
	if ( negative && !Next() ) {
		return false;
	}
	if ( type != TOKEN_NUMBER ) {
		return FailAtToken( "a number" );
	}

	result.value = static_cast<float>( negative ? -number : number );
	result.range = { begin, token.end };

	if ( !std::isfinite( result.value ) ) {
		return Fail( "the number is too large" );
	}
	return true;
}

// ( 1 2 3 )
bool idEditMapParser::ParseNumbers( mapNumber_t *numbers, int count ) {
	if ( !Expect( '(' ) ) {
		return false;
	}
	for ( int i = 0; i < count; i++ ) {
		if ( !ParseNumber( numbers[i] ) ) {
			return false;
		}
	}
	return Expect( ')' );
}

bool idEditMapParser::ParseMaterial( mapRange_t &material ) {
	if ( !Next() ) {
		return false;
	}
	if ( type != TOKEN_STRING && type != TOKEN_NAME ) {
		return FailAtToken( "a material" );
	}
	material = token;
	return true;
}

// the key is the token at hand
bool idEditMapParser::ParseKey( mapKey_t &key, bool quoted ) {
	key.key = token;

	if ( !Next() ) {
		return false;
	}
	if ( firstOnLine || type == TOKEN_END || type == TOKEN_SIGN
		|| ( quoted && type != TOKEN_STRING ) ) {
		return FailAtToken( quoted ? "a value in quotes on the line of its key"
								   : "a value on the line of its key" );
	}
	key.value = token;
	return true;
}

/*
==============================================================================

    Primitives

==============================================================================
*/

bool idEditMapParser::ParseBrush( mapPrimitiveBody_t &body ) {
	const bool quake = body.type == MAP_BRUSH_QUAKE;

	if ( !quake && !Expect( '{' ) ) {
		return false;
	}

	while ( true ) {
		if ( !Next() ) {
			return false;
		}
		if ( IsSign( '}' ) ) {
			break;
		}
		if ( type == TOKEN_STRING && !quake ) {
			if ( !ParseKey( body.keys.emplace_back(), true ) ) {
				return false;
			}
			continue;
		}
		if ( !IsSign( '(' ) ) {
			return FailAtToken( "a side of the brush" );
		}

		mapFace_t &face = body.faces.emplace_back();
		face.range.begin = token.begin;
		position = token.begin;

		if ( body.HasPoints() ) {
			for ( int i = 0; i < 9; i += 3 ) {
				if ( !ParseNumbers( &face.place[i], 3 ) ) {
					return false;
				}
			}
		} else if ( !ParseNumbers( face.place.data(), 4 ) ) {
			return false;
		}

		if ( body.HasMatrix()
			&& ( !Expect( '(' ) || !ParseNumbers( &face.matrix[0], 3 )
				|| !ParseNumbers( &face.matrix[3], 3 ) || !Expect( ')' ) ) ) {
			return false;
		}

		if ( !ParseMaterial( face.material ) ) {
			return false;
		}
		face.range.end = token.end;

		// shift, rotation and scale in the oldest format
		mapNumber_t ignored;
		for ( int i = 0; quake && i < 5; i++ ) {
			if ( !ParseNumber( ignored ) ) {
				return false;
			}
		}

		// The flags of Quake 2, nobody reads them. As for idMapFile a minus
		// is one of them
		size_t last = position;
		for ( int i = 0; i < 3; i++ ) {
			if ( !Next() ) {
				return false;
			}
			if ( firstOnLine || !( type == TOKEN_NUMBER || IsSign( '-' ) ) ) {
				break;
			}
			last = position;
		}
		position = last;
	}

	// the brace of what is around it
	return quake || Expect( '}' );
}

bool idEditMapParser::ParsePatch( mapPrimitiveBody_t &body ) {
	if ( !Expect( '{' ) || !ParseMaterial( body.material ) ) {
		return false;
	}

	body.info.resize( body.type == MAP_PATCH_DEF3 ? 7 : 5 );
	if ( !ParseNumbers(
			 body.info.data(), static_cast<int>( body.info.size() ) ) ) {
		return false;
	}

	// it is written one point after another, so a wrong size ends soon
	constexpr float MAX_SIZE = 4096.0f;
	if ( body.info[0].value < 0.0f || body.info[1].value < 0.0f
		|| body.info[0].value > MAX_SIZE || body.info[1].value > MAX_SIZE ) {
		return Fail( "a patch can't have this size" );
	}
	body.width = static_cast<int>( body.info[0].value );
	body.height = static_cast<int>( body.info[1].value );

	if ( !Expect( '(' ) ) {
		return false;
	}
	for ( int i = 0; i < body.width; i++ ) {
		if ( !Expect( '(' ) ) {
			return false;
		}
		for ( int j = 0; j < body.height; j++ ) {
			body.points.resize( body.points.size() + 5 );
			if ( !ParseNumbers( &body.points[body.points.size() - 5], 5 ) ) {
				return false;
			}
		}
		if ( !Expect( ')' ) ) {
			return false;
		}
	}
	if ( !Expect( ')' ) ) {
		return false;
	}

	// key/values, and words of others that the engine skips
	while ( true ) {
		if ( !Next() ) {
			return false;
		}
		if ( IsSign( '}' ) ) {
			return Expect( '}' );
		}
		if ( type == TOKEN_END || type == TOKEN_SIGN ) {
			return FailAtToken( "a key or the end of the patch" );
		}
		if ( type == TOKEN_STRING
			&& !ParseKey( body.keys.emplace_back(), true ) ) {
			return false;
		}
	}
}

// the opening brace is the token at hand
bool idEditMapParser::ParseBody(
	mapPrimitive_t &primitive, mapPrimitiveBody_t &body ) {
	static constexpr struct {
		std::string_view   name;
		mapPrimitiveType_t type;
	} keywords[] = {
		{ "brushDef", MAP_BRUSH_DEF },
		{ "brushDef2", MAP_BRUSH_DEF2 },
		{ "brushDef3", MAP_BRUSH_DEF3 },
		{ "patchDef2", MAP_PATCH_DEF2 },
		{ "patchDef3", MAP_PATCH_DEF3 },
	};

	body.keys.clear();
	body.faces.clear();
	body.points.clear();
	primitive.range.begin = token.begin;

	if ( !Next() ) {
		return false;
	}

	if ( IsSign( '(' ) ) {
		position = token.begin;
		body.type = MAP_BRUSH_QUAKE;
	} else {
		const std::string_view name = token.In( text );
		const auto             keyword =
			std::ranges::find_if( keywords, [&]( const auto &known ) {
				return EditText_Equal( known.name, name );
			} );

		if ( keyword == std::end( keywords ) ) {
			return FailAtToken( "brushDef3, patchDef2 or one of their kind" );
		}
		body.type = keyword->type;
	}

	if ( body.IsPatch() ? !ParsePatch( body ) : !ParseBrush( body ) ) {
		return false;
	}
	primitive.type = body.type;
	primitive.range.end = token.end;
	return true;
}

bool idEditMapParser::ParsePrimitive(
	mapPrimitive_t &primitive, mapPrimitiveBody_t &body ) {
	if ( !Expect( '{' ) || !ParseBody( primitive, body ) || !Next() ) {
		return false;
	}
	return type == TOKEN_END || FailAtToken( "nothing after the primitive" );
}

/*
==============================================================================

    Entities

==============================================================================
*/

// the opening brace is the token at hand
bool idEditMapParser::ParseEntity( mapEntity_t &entity ) {
	const size_t begin = token.begin;

	while ( true ) {
		if ( !Next() ) {
			return false;
		}
		if ( IsSign( '}' ) ) {
			entity.range = { begin, token.end };
			return true;
		}

		if ( IsSign( '{' ) ) {
			mapPrimitive_t primitive;

			if ( const mapPrimitive_t *known =
					 cache ? cache->PrimitiveAt( token.begin ) : nullptr ) {
				primitive = *known;
				primitive.range = { token.begin,
					token.begin + known->range.Length() };
				position = primitive.range.end;
			} else if ( !ParseBody( primitive, scratch ) ) {
				return false;
			}

			primitive.range.begin -= begin;
			primitive.range.end -= begin;
			entity.primitives.push_back( primitive );
			continue;
		}

		if ( type == TOKEN_END || type == TOKEN_SIGN ) {
			return FailAtToken( "a key, a primitive or the end of the entity" );
		}

		mapKey_t key;
		if ( !ParseKey( key, false ) ) {
			return false;
		}
		for ( mapRange_t *range : { &key.key, &key.value } ) {
			range->begin -= begin;
			range->end -= begin;
		}
		entity.keys.push_back( key );
	}
}

bool idEditMapParser::ParseMap(
	float &version, std::vector<mapEntity_t> &entities ) {
	version = 1.0f;

	if ( !Next() ) {
		return false;
	}
	if ( type == TOKEN_NAME && token.In( text ) == "Version" ) {
		mapNumber_t number;

		if ( !ParseNumber( number ) || !Next() ) {
			return false;
		}
		version = number.value;
	}

	while ( type != TOKEN_END ) {
		if ( !IsSign( '{' ) ) {
			return FailAtToken( "an entity" );
		}

		if ( const mapEntity_t *known =
				 cache ? cache->EntityAt( token.begin ) : nullptr ) {
			entities.push_back( *known );
			entities.back().range = { token.begin,
				token.begin + known->range.Length() };
			position = entities.back().range.end;
		} else if ( !ParseEntity( entities.emplace_back() ) ) {
			return false;
		}
		if ( !Next() ) {
			return false;
		}
	}
	return true;
}
