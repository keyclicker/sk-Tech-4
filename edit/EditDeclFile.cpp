// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <ranges>

#include "EditDeclFile.h"
#include "EditLexer.h"
#include "EditPrimitive.h"
#include "EditReferences.h"

/*
==============================================================================

    Types and folders

    The types of the engine are in idDeclManagerLocal::Init, those of the game
    in idGameLocal::Init.

==============================================================================
*/

static const editDeclType_t declTypes[] = {
	{ "table", DECL_TABLE, "numbers that a material looks up", DECL_MATERIAL },
	{ "material", DECL_MATERIAL, "how a surface or a light looks",
		DECL_MATERIAL },
	{ "skin", DECL_SKIN, "other materials for a model", DECL_SKIN },
	{ "sound", DECL_SOUND, "a sound shader: sound files and how they play",
		DECL_SOUND },
	{ "entityDef", DECL_ENTITYDEF,
		"a class of entities, or other keys and values of the game",
		DECL_ENTITYDEF },
	{ "mapDef", DECL_MAPDEF, "a map for the menus and multiplayer",
		DECL_ENTITYDEF },
	{ "fx", DECL_FX, "an effect of lights, sounds, models and particles",
		DECL_FX },
	{ "particle", DECL_PARTICLE, "a particle system", DECL_PARTICLE },
	{ "articulatedFigure", DECL_AF, "bodies and joints of a ragdoll", DECL_AF },
	{ "pda", DECL_PDA, "a PDA with its emails, audio and video logs",
		DECL_PDA },
	{ "email", DECL_EMAIL, "an email of a PDA", DECL_PDA },
	{ "video", DECL_VIDEO, "a video log of a PDA", DECL_PDA },
	{ "audio", DECL_AUDIO, "an audio log of a PDA", DECL_PDA },
	{ "model", DECL_MODELDEF, "an animated model: a mesh and its animations",
		DECL_ENTITYDEF },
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

const editDeclFolder_t &EditDecl_FolderForType( declType_t type ) {
	const auto known =
		std::ranges::find( declTypes, type, &editDeclType_t::type );
	return *std::ranges::find(
		declFolders, known->home, &editDeclFolder_t::type );
}

std::string EditDecl_CanonicalName( std::string_view name ) {
	std::string canonical;

	for ( const char c : name.substr( 0, name.rfind( '.' ) ) ) {
		canonical += c == '\\' ? '/' : idStr::ToLower( c );
	}
	return canonical;
}

bool EditDecl_IsPlainName( std::string_view name ) {
	const std::string text( name );
	idEditLexer       src( text, 0, text.size() );
	idToken           token;

	return src.Read( token ) && token.type == TT_NAME && name == token.c_str()
		&& !EditDecl_CanonicalName( name ).empty()
		&& EditDecl_TypeFromName( name ) == DECL_MAX_TYPES;
}

/*
==============================================================================

    idEditDeclFile

==============================================================================
*/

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

	idEditLexer src( bytes, 0, bytes.size() );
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

		if ( idEditLexer::IsSign( token, '{' ) ) {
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
		if ( idEditLexer::IsSign( token, '{' ) ) {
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

		if ( !src.Read( token ) || !idEditLexer::IsSign( token, '{' ) ) {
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
	idEditLexer src( text.Bytes(), decl.body.begin, decl.body.end );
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

/*
==============================================================================

    Changes

==============================================================================
*/

editHunk_t idEditDeclFile::Hunk(
	mapRange_t range, std::string inserted ) const {
	return { range.begin, std::string( range.In( text.Bytes() ) ),
		std::move( inserted ) };
}

/*
================
idEditDeclFile::RemoveLines

Remove a range, and all of its lines if there is nothing else on them
================
*/
editHunk_t idEditDeclFile::RemoveLines( mapRange_t range ) const {
	const std::string_view bytes = text.Bytes();
	const size_t           start = EditText_LineStart( bytes, range.begin );
	const size_t           stop = EditText_LineEnd( bytes, range.end );
	std::string_view       after = mapRange_t{ range.end, stop }.In( bytes );

	if ( after.ends_with( '\n' ) ) {
		after.remove_suffix( 1 );
	}
	if ( EditText_IsBlank( mapRange_t{ start, range.begin }.In( bytes ) )
		&& EditText_IsBlank( after ) ) {
		range = { start, stop };
	}
	return Hunk( range, {} );
}

/*
================
idEditDeclFile::CompleteText

A decl as it goes into the file. The file reads it before anybody sees it
================
*/
editResult_t<std::string> idEditDeclFile::CompleteText(
	declType_t type, std::string_view declName, std::string_view given ) const {
	const std::string trimmed( given.substr(
		std::min( given.find_first_not_of( " \t\r\n" ), given.size() ) ) );
	std::string       complete;

	if ( trimmed.starts_with( '{' ) ) {
		// nobody writes the type of a material
		if ( type != DECL_MATERIAL ) {
			complete = std::string( EditDecl_TypeName( type ) ) + " ";
		}
		complete += declName;
		complete += trimmed.starts_with( "{\n" ) || trimmed.starts_with( "{\r" )
			? "\n"
			: " ";
	}
	complete += trimmed;
	complete.erase( complete.find_last_not_of( " \t\r\n" ) + 1 );

	idEditDeclFile file;
	if ( const auto opened = file.Open( idEditText( complete ), name );
		!opened ) {
		return std::unexpected( opened.error() );
	}

	std::string message;
	int         line = 0;
	if ( !file.problems.empty() ) {
		message = file.problems[0].message;
		line = file.problems[0].line;
	} else if ( file.decls.size() != 1 ) {
		message =
			"there are " + std::to_string( file.decls.size() ) + " decls in it";
	} else if ( file.decls[0].type != type
		|| file.decls[0].name != EditDecl_CanonicalName( declName ) ) {
		message = "it is "
			+ std::string( EditDecl_TypeName( file.decls[0].type ) ) + " \""
			+ file.decls[0].name + "\"";
	}

	if ( !message.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = "the text is not the decl \"" + std::string( declName )
				+ "\": " + message,
			.line = line } );
	}
	return text.WithLineEnds( complete );
}

editResult_t<void> idEditDeclFile::Replace(
	const editDecl_t &decl, std::string_view given ) {
	const std::string_view trimmed = given.substr(
		std::min( given.find_first_not_of( " \t\r\n" ), given.size() ) );

	return CompleteText( decl.type, decl.name, given )
		.and_then( [&]( std::string complete ) {
			// the name keeps its spelling if there is none in the text
			if ( trimmed.starts_with( '{' ) ) {
				return Change( { Hunk(
					decl.body, complete.substr( complete.find( '{' ) ) ) } );
			}
			return Change( { Hunk( decl.range, std::move( complete ) ) } );
		} );
}

editResult_t<void> idEditDeclFile::Add(
	declType_t type, std::string_view declName, std::string_view given ) {
	return CompleteText( type, declName, given )
		.and_then( [&]( const std::string &complete ) {
			const std::string &bytes = text.Bytes();
			const std::string  lineEnd( text.LineEnd() );
			std::string        added;

			if ( !bytes.empty() ) {
				added = bytes.ends_with( '\n' ) ? lineEnd : lineEnd + lineEnd;
			}
			added += complete + lineEnd;
			return Change( { { bytes.size(), "", std::move( added ) } } );
		} );
}

/*
================
idEditDeclFile::Remove
================
*/
editResult_t<void> idEditDeclFile::Remove( const editDecl_t &decl ) {
	const std::string_view bytes = text.Bytes();
	editHunk_t             hunk = RemoveLines( decl.range );
	size_t                 begin = hunk.offset;
	size_t                 end = hunk.End();

	const auto lineAt = [&]( size_t offset ) {
		std::string_view line =
			bytes.substr( offset, EditText_LineEnd( bytes, offset ) - offset );
		return line.substr( 0, line.find_last_not_of( "\r\n" ) + 1 );
	};
	const auto above = [&] { return EditText_LineStart( bytes, begin - 1 ); };

	if ( begin == EditText_LineStart( bytes, begin )
		&& end == EditText_LineEnd( bytes, end - 1 ) ) {
		while ( begin > 0 ) {
			const std::string_view line = lineAt( above() );
			const size_t           word = line.find_first_not_of( " \t" );

			if ( word == std::string_view::npos
				|| !line.substr( word ).starts_with( "//" ) ) {
				break;
			}
			begin = above();
		}

		// one empty line is left of two
		if ( end < bytes.size() && EditText_IsBlank( lineAt( end ) )
			&& ( begin == 0 || EditText_IsBlank( lineAt( above() ) ) ) ) {
			end = EditText_LineEnd( bytes, end );
		}
	}
	return Change( { Hunk( { begin, end }, {} ) } );
}

/*
================
NewKey

A key like the one above it: the same indent, and the value in the same column
================
*/
static std::string NewKey( std::string_view bytes, const editDeclKey_t &above,
	std::string_view key, std::string_view value ) {
	const size_t start = EditText_LineStart( bytes, above.keyRange.begin );
	const std::string_view indent =
		mapRange_t{ start, above.keyRange.begin }.In( bytes );
	const std::string_view gap =
		mapRange_t{ above.keyRange.end, above.valueRange.begin }.In( bytes );
	std::string       line = "\"" + std::string( key ) + "\"";
	const std::string quoted = "\"" + std::string( value ) + "\"";

	// it shares the line with others
	if ( !EditText_IsBlank( indent ) ) {
		return " " + line + " " + quoted;
	}

	const auto columnOf = []( std::string_view text ) {
		int column = 0;
		for ( const char c : text ) {
			column = c == '\t' ? ( column / 4 + 1 ) * 4 : column + 1;
		}
		return column;
	};
	const int wanted =
		columnOf( mapRange_t{ start, above.valueRange.begin }.In( bytes ) );

	line.insert( 0, indent );
	do {
		line += gap.contains( '\t' ) ? '\t' : ' ';
	} while ( !gap.contains( '\n' ) && columnOf( line ) < wanted );
	return "\n" + line + quoted;
}

/*
================
idEditDeclFile::SetKey

The last one counts if a key is there more than once
================
*/
editResult_t<void> idEditDeclFile::SetKey(
	const editDecl_t &decl, std::string_view key, std::string_view value ) {
	for ( const editResult_t<void> &checked :
		{ EditText_CheckString( key, "a key" ),
			EditText_CheckString( value, "a value" ) } ) {
		if ( !checked ) {
			return checked;
		}
	}

	if ( !text.Get( decl.body.end - 1, 1 ).starts_with( '}' ) ) {
		return ErrorAt( decl.range.begin, EDIT_INVALID_FILE,
			"\"" + decl.name + "\" has no closing brace" );
	}

	const std::vector<editDeclKey_t> keys = KeysOf( decl );
	for ( const editDeclKey_t &known : keys | std::views::reverse ) {
		if ( EditText_Equal( known.key, key ) ) {
			return Change( { Hunk(
				known.valueRange, "\"" + std::string( value ) + "\"" ) } );
		}
	}

	if ( !keys.empty() ) {
		const std::string added =
			NewKey( text.Bytes(), keys.back(), key, value );
		size_t at = keys.back().valueRange.end;

		// a comment stays with its key
		const size_t           stop = EditText_LineEnd( text.Bytes(), at );
		const std::string_view rest = mapRange_t{ at, stop }.In( text.Bytes() );
		const size_t           word = rest.find_first_not_of( " \t" );
		if ( added.starts_with( '\n' ) && word != std::string_view::npos
			&& rest.substr( word ).starts_with( "//" ) ) {
			at += rest.find_last_not_of( "\r\n" ) + 1;
		}
		return Change( { { at, "", text.WithLineEnds( added ) } } );
	}

	std::string line = "\n";
	EditText_AppendKey( line, key, value, "\t" );

	// what is between the braces already has its line end, or gets one
	const mapRange_t inside = { decl.body.begin + 1, decl.body.end - 1 };
	if ( inside.In( text.Bytes() ).contains( '\n' ) ) {
		line.pop_back();
		return Change( { { inside.begin, "", text.WithLineEnds( line ) } } );
	}
	return Change( { Hunk( inside, text.WithLineEnds( line ) ) } );
}

editResult_t<void> idEditDeclFile::RemoveKey(
	const editDecl_t &decl, std::string_view key ) {
	editHunks_t hunks;

	for ( const editDeclKey_t &known : KeysOf( decl ) ) {
		if ( EditText_Equal( known.key, key ) ) {
			hunks.push_back(
				RemoveLines( { known.keyRange.begin, known.valueRange.end } ) );
		}
	}
	if ( hunks.empty() ) {
		return EditFail( EDIT_NOT_FOUND,
			"\"" + decl.name + "\" has no key \"" + std::string( key )
				+ "\" of its own",
			name );
	}
	return Change( std::move( hunks ) );
}
