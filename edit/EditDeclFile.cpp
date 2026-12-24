// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditDeclFile.h"
#include "EditReferences.h"

/*
==============================================================================

    Types and folders

    The types of the engine are in idDeclManagerLocal::Init, those of the game
    in idGameLocal::Init.

==============================================================================
*/

static const editDeclType_t declTypes[] = {
	{ "table", DECL_TABLE, "numbers that a material looks up" },
	{ "material", DECL_MATERIAL, "how a surface or a light looks" },
	{ "skin", DECL_SKIN, "other materials for a model" },
	{ "sound", DECL_SOUND, "a sound shader: sound files and how they play" },
	{ "entityDef", DECL_ENTITYDEF,
		"a class of entities, or other keys and values of the game" },
	{ "mapDef", DECL_MAPDEF, "a map for the menus and multiplayer" },
	{ "fx", DECL_FX, "an effect of lights, sounds, models and particles" },
	{ "particle", DECL_PARTICLE, "a particle system" },
	{ "articulatedFigure", DECL_AF, "bodies and joints of a ragdoll" },
	{ "pda", DECL_PDA, "a PDA with its emails, audio and video logs" },
	{ "email", DECL_EMAIL, "an email of a PDA" },
	{ "video", DECL_VIDEO, "a video log of a PDA" },
	{ "audio", DECL_AUDIO, "an audio log of a PDA" },
	{ "model", DECL_MODELDEF, "an animated model: a mesh and its animations" },
};

// for the exporter of Maya, which is gone. The engine skips them
static const char *const EXPORT_TYPE = "export";

static const editDeclFolder_t declFolders[] = {
	{ "materials", ".mtr", DECL_MATERIAL },
	{ "skins", ".skin", DECL_SKIN },
	{ "sound", ".sndshd", DECL_SOUND },
	{ "def", ".def", DECL_ENTITYDEF },
	{ "fx", ".fx", DECL_FX },
	{ "particles", ".prt", DECL_PARTICLE },
	{ "af", ".af", DECL_AF },
	{ "newpdas", ".pda", DECL_PDA },
};

std::span<const editDeclType_t> EditDecl_Types() {
	return declTypes;
}

std::span<const editDeclFolder_t> EditDecl_Folders() {
	return declFolders;
}

const char *EditDecl_TypeName( declType_t type ) {
	const auto found =
		std::ranges::find( declTypes, type, &editDeclType_t::type );
	return found != std::end( declTypes ) ? found->name : "unknown";
}

declType_t EditDecl_TypeFromName( std::string_view name ) {
	for ( const editDeclType_t &type : declTypes ) {
		if ( EditText_Equal( type.name, name ) ) {
			return type.type;
		}
	}
	return EditText_Equal( name, EXPORT_TYPE ) ? DECL_MODELEXPORT
											   : DECL_MAX_TYPES;
}

const editDeclFolder_t *EditDecl_FolderForPath( std::string_view path ) {
	const size_t slash = path.find( '/' );
	const size_t dot = path.rfind( '.' );

	// folders below it are not read
	if ( slash == std::string_view::npos || dot == std::string_view::npos
		|| path.rfind( '/' ) != slash ) {
		return nullptr;
	}

	for ( const editDeclFolder_t &folder : declFolders ) {
		if ( EditText_Equal( path.substr( 0, slash ), folder.folder )
			&& EditText_Equal( path.substr( dot ), folder.extension ) ) {
			return &folder;
		}
	}
	return nullptr;
}

std::string EditDecl_CanonicalName( std::string_view name ) {
	std::string canonical;

	for ( const char c : name.substr( 0, name.rfind( '.' ) ) ) {
		canonical += c == '\\' ? '/' : idStr::ToLower( c );
	}
	return canonical;
}

/*
==============================================================================

    idEditDeclFile

==============================================================================
*/

// The lexer of the decl manager, that keeps what is wrong to itself
class idDeclLexer {
public:
	idDeclLexer( const std::string &text, size_t begin, size_t end )
		: begin( begin ),
		  src( DECL_LEXER_FLAGS | LEXFL_NOERRORS | LEXFL_NOWARNINGS ) {
		src.LoadMemory( text.data() + begin, end - begin, "decl" );
	}

	bool Read( idToken &token ) { return src.ReadToken( &token ); }
	void Unread( const idToken &token ) { src.UnreadToken( &token ); }
	bool SkipBraces( bool isOpen ) { return src.SkipBracedSection( !isOpen ); }

	// it met something that it can't read, and stopped there
	bool IsStuck() const { return src.HadError(); }

	// of the token that was read last
	mapRange_t Range() const {
		return { begin + src.GetLastWhiteSpaceEnd(), End() };
	}
	size_t End() const {
		return begin + const_cast<idLexer &>( src ).GetFileOffset();
	}

private:
	size_t  begin;
	idLexer src;
};

static bool IsOpenBrace( const idToken &token ) {
	return token.type == TT_PUNCTUATION && token == "{";
}

/*
================
idEditDeclFile::Parse

What idDeclFile::LoadAndParse does with a file
================
*/
editResult_t<void> idEditDeclFile::Parse( const editHunks_t & ) {
	const std::string      &bytes = text.Bytes();
	const editDeclFolder_t *folder = EditDecl_FolderForPath( name );
	const declType_t defaultType = folder ? folder->type : DECL_MAX_TYPES;

	idDeclLexer src( bytes, 0, bytes.size() );
	idToken     token;

	// lines are counted along, PlaceOf would start at the top for each
	size_t lineOffset = 0;
	int    line = 1;

	const auto lineOf = [&]( size_t offset ) {
		line += std::count(
			bytes.begin() + lineOffset, bytes.begin() + offset, '\n' );
		lineOffset = offset;
		return line;
	};

	decls.clear();
	problems.clear();

	while ( src.Read( token ) ) {
		const mapRange_t first = src.Range();
		const int        firstLine = lineOf( first.begin );
		declType_t       type = EditDecl_TypeFromName( token.c_str() );

		if ( IsOpenBrace( token ) ) {
			problems.push_back( { "a decl without a name", firstLine } );
			src.SkipBraces( true );
			continue;
		}
		if ( type == DECL_MAX_TYPES ) {
			if ( defaultType == DECL_MAX_TYPES ) {
				problems.push_back( { "a decl without a type", firstLine } );
				continue;
			}
			type = defaultType;
			src.Unread( token );
		}

		if ( !src.Read( token ) ) {
			problems.push_back( { "a type without a decl", firstLine } );
			break;
		}
		if ( IsOpenBrace( token ) ) {
			problems.push_back( { "a decl without a name", firstLine } );
			src.SkipBraces( true );
			continue;
		}
		if ( type == DECL_MODELEXPORT ) {
			src.SkipBraces( false );
			continue;
		}

		editDecl_t decl = { .type = type,
			.name = EditDecl_CanonicalName( token.c_str() ),
			.range = first,
			.nameRange = src.Range(),
			.line = firstLine };

		if ( !src.Read( token ) || !IsOpenBrace( token ) ) {
			problems.push_back(
				{ "expected { after the name \"" + decl.name + "\"",
					lineOf( decl.nameRange.begin ) } );
			continue;
		}
		decl.body = src.Range();

		// the engine takes one that is cut off as it is
		if ( !src.SkipBraces( true ) ) {
			problems.push_back(
				{ "\"" + decl.name + "\" has no closing brace", firstLine } );
		}
		decl.body.end = decl.range.end = src.End();
		decls.push_back( std::move( decl ) );
	}

	if ( src.IsStuck() ) {
		problems.push_back( { "the engine can't read on from here",
			lineOf( std::max( src.End(), lineOffset ) ) } );
	}
	return {};
}

const editDecl_t *idEditDeclFile::Find(
	declType_t type, std::string_view declName ) const {
	const auto found =
		std::ranges::find_if( decls, [&]( const editDecl_t &decl ) {
			return decl.type == type && decl.name == declName;
		} );
	return found != decls.end() ? &*found : nullptr;
}

/*
================
idEditDeclFile::KeysOf

What idDeclEntityDef::Parse does with a decl
================
*/
std::vector<editDeclKey_t> idEditDeclFile::KeysOf( const editDecl_t &decl,
	std::vector<editDeclProblem_t> *keyProblems ) const {
	std::vector<editDeclKey_t> keys;
	idDeclLexer src( text.Bytes(), decl.body.begin, decl.body.end );
	idToken     token;

	size_t lineOffset = decl.range.begin;
	int    line = decl.line;

	const auto fail = [&]( std::string message ) {
		if ( keyProblems ) {
			keyProblems->push_back( { std::move( message ), line } );
		}
	};

	src.Read( token ); // the brace
	while ( src.Read( token ) && token != "}" ) {
		editDeclKey_t key = { .key = token.c_str(), .keyRange = src.Range() };

		line += std::count( text.Bytes().begin() + lineOffset,
			text.Bytes().begin() + key.keyRange.begin, '\n' );
		lineOffset = key.keyRange.begin;
		key.line = line;

		if ( token.type != TT_STRING ) {
			fail( "expected a key in quotes, but found \"" + key.key + "\"" );
			return keys;
		}
		if ( !src.Read( token ) || src.Range().end == decl.body.end ) {
			fail( "the key \"" + key.key + "\" has no value" );
			return keys;
		}

		key.value = token.c_str();
		key.valueRange = src.Range();
		keys.push_back( std::move( key ) );
	}
	return keys;
}
