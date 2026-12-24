/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "precompiled.h"

#define MAX_DEFINEPARMS 128

// how deep a define may be inside of others, id's files need a few levels
constexpr int MAX_DEFINE_EXPANSIONS = 256;
#define DEFINEHASHSIZE 2048

#define TOKEN_FL_RECURSIVE_DEFINE 1

define_t *idParser::globaldefines;

/*
================
idParser::SetBaseFolder
================
*/
void idParser::SetBaseFolder( const char *path ) {
	idLexer::SetBaseFolder( path );
}

/*
================
idParser::AddGlobalDefine
================
*/
int idParser::AddGlobalDefine( const char *string ) {
	define_t *define;

	define = idParser::DefineFromString( string );
	if ( !define ) {
		return false;
	}
	define->next = globaldefines;
	globaldefines = define;
	return true;
}

/*
================
idParser::RemoveGlobalDefine
================
*/
int idParser::RemoveGlobalDefine( const char *name ) {
	define_t *d, *prev;

	for ( prev = nullptr, d = idParser::globaldefines; d;
		prev = d, d = d->next ) {
		if ( !strcmp( d->name, name ) ) {
			break;
		}
	}
	if ( d ) {
		if ( prev ) {
			prev->next = d->next;
		} else {
			idParser::globaldefines = d->next;
		}
		idParser::FreeDefine( d );
		return true;
	}
	return false;
}

/*
================
idParser::RemoveAllGlobalDefines
================
*/
void idParser::RemoveAllGlobalDefines() {
	define_t *define;

	for ( define = globaldefines; define; define = globaldefines ) {
		globaldefines = globaldefines->next;
		idParser::FreeDefine( define );
	}
}

/*
==============================================================================

idParser

==============================================================================
*/

/*
================
PC_NameHash
================
*/
ID_INLINE int PC_NameHash( const char *name ) {
	int hash, i;

	hash = 0;
	for ( i = 0; name[i] != '\0'; i++ ) {
		hash += name[i] * ( 119 + i );
	}
	hash = ( hash ^ ( hash >> 10 ) ^ ( hash >> 20 ) ) & ( DEFINEHASHSIZE - 1 );
	return hash;
}

/*
================
idParser::AddDefineToHash
================
*/
void idParser::AddDefineToHash( define_t *define, define_t **definehash ) {
	int hash;

	hash = PC_NameHash( define->name );
	define->hashnext = definehash[hash];
	definehash[hash] = define;
}

/*
================
FindHashedDefine
================
*/
define_t *idParser::FindHashedDefine(
	define_t **definehash, const char *name ) {
	define_t *d;
	int       hash;

	hash = PC_NameHash( name );
	for ( d = definehash[hash]; d; d = d->hashnext ) {
		if ( !strcmp( d->name, name ) ) {
			return d;
		}
	}
	return nullptr;
}

/*
================
idParser::FindDefineParm
================
*/
int idParser::FindDefineParm( define_t *define, const char *name ) {
	idToken *p;
	int      i;

	i = 0;
	for ( p = define->parms; p; p = p->next ) {
		if ( ( *p ) == name ) {
			return i;
		}
		i++;
	}
	return -1;
}

/*
================
idParser::tokenList_t::Append
================
*/
void idParser::tokenList_t::Append( const idToken &token ) {
	AppendToken( &first, &last, token );
}

/*
================
idParser::AppendToken

Adds a copy of the token to a chain, first and last are its ends
================
*/
void idParser::AppendToken(
	idToken **first, idToken **last, const idToken &token ) {
	auto *copy = new idToken( token );
	copy->next = nullptr;

	if ( *last ) {
		( *last )->next = copy;
	} else {
		*first = copy;
	}
	*last = copy;
}

/*
================
idParser::FreeTokens
================
*/
void idParser::FreeTokens( idToken *tokens ) {
	while ( tokens ) {
		idToken *next = tokens->next;
		delete tokens;
		tokens = next;
	}
}

/*
================
idParser::CopyDefine
================
*/
define_t *idParser::CopyDefine( define_t *define ) {
	tokenList_t tokens, parms;

	auto *newdefine = (define_t *)Mem_Alloc(
		sizeof( define_t ) + strlen( define->name ) + 1 );
	// copy the define name
	newdefine->name = (char *)newdefine + sizeof( define_t );
	strcpy( newdefine->name, define->name );
	newdefine->flags = define->flags;
	newdefine->builtin = define->builtin;
	newdefine->numparms = define->numparms;
	// the define is not linked
	newdefine->next = nullptr;
	newdefine->hashnext = nullptr;

	for ( idToken *token = define->tokens; token; token = token->next ) {
		tokens.Append( *token );
	}
	for ( idToken *token = define->parms; token; token = token->next ) {
		parms.Append( *token );
	}
	newdefine->tokens = std::exchange( tokens.first, nullptr );
	newdefine->parms = std::exchange( parms.first, nullptr );

	return newdefine;
}

/*
================
idParser::FreeDefine
================
*/
void idParser::FreeDefine( define_t *define ) {
	FreeTokens( define->parms );
	FreeTokens( define->tokens );
	// free the define
	Mem_Free( define );
}

/*
================
idParser::DefineFromString
================
*/
define_t *idParser::DefineFromString( const char *string ) {
	idParser src;
	idLexer  nameSrc( string, strlen( string ), "*defineString" );
	idToken  name;

	if ( !src.LoadMemory( string, strlen( string ), "*defineString" ) ) {
		return nullptr;
	}
	// create a define from the source
	if ( !src.Directive_define() || !nameSrc.ReadToken( &name ) ) {
		return nullptr;
	}
	// the global defines are in the source as well
	return src.CopyDefine( src.FindHashedDefine( src.definehash, name ) );
}

/*
================
idParser::Error
================
*/
void idParser::Error( const char *str, ... ) const {
	char    text[MAX_STRING_CHARS];
	va_list ap;

	va_start( ap, str );
	idStr::vsnPrintf( text, sizeof( text ), str, ap );
	va_end( ap );
	if ( idParser::scriptstack ) {
		idParser::scriptstack->Error( "%s", text );
	}
}

/*
================
idParser::Warning
================
*/
void idParser::Warning( const char *str, ... ) const {
	char    text[MAX_STRING_CHARS];
	va_list ap;

	va_start( ap, str );
	idStr::vsnPrintf( text, sizeof( text ), str, ap );
	va_end( ap );
	if ( idParser::scriptstack ) {
		idParser::scriptstack->Warning( "%s", text );
	}
}

/*
================
idParser::PushIndent
================
*/
void idParser::PushIndent( int type, int skip, int taken ) {
	indent_t *indent;

	indent = (indent_t *)Mem_Alloc( sizeof( indent_t ) );
	indent->type = type;
	indent->script = idParser::scriptstack;
	indent->skip = ( skip != 0 );
	indent->taken = ( taken || !skip );
	idParser::skip += indent->skip;
	indent->next = idParser::indentstack;
	idParser::indentstack = indent;
}

/*
================
idParser::PopIndent

Returns false if the current script has no indent
================
*/
bool idParser::PopIndent( indent_t &indent ) {
	indent_t *top = indentstack;

	// must be an indent from the current script
	if ( !top || top->script != scriptstack ) {
		return false;
	}

	indent = *top;
	indentstack = top->next;
	skip -= top->skip;
	Mem_Free( top );

	return true;
}

/*
================
idParser::PushScript
================
*/
void idParser::PushScript( idLexer *script ) {
	idLexer *s;

	for ( s = idParser::scriptstack; s; s = s->next ) {
		if ( !idStr::Icmp( s->GetFileName(), script->GetFileName() ) ) {
			idParser::Warning(
				"'%s' recursively included", script->GetFileName() );
			delete script;
			return;
		}
	}
	// push the script on the script stack
	script->next = idParser::scriptstack;
	idParser::scriptstack = script;
}

/*
================
idParser::ReadSourceToken
================
*/
int idParser::ReadSourceToken( idToken *token ) {
	idToken *t;
	idLexer *script;
	indent_t indent;
	int      changedScript;

	if ( !idParser::scriptstack ) {
		idLib::common->FatalError( "idParser::ReadSourceToken: not loaded" );
		return false;
	}
	changedScript = 0;
	// if there's no token already available
	while ( !idParser::tokens ) {
		// if there's a token to read from the script
		if ( idParser::scriptstack->ReadToken( token ) ) {
			token->linesCrossed += changedScript;

			// set the marker based on the start of the token read in
			if ( !marker_p ) {
				marker_p = token->whiteSpaceEnd_p;
			}
			return true;
		}
		// if at the end of the script
		if ( idParser::scriptstack->EndOfFile() ) {
			// remove all indents of the script
			while ( idParser::indentstack
				&& idParser::indentstack->script == idParser::scriptstack ) {
				idParser::Warning( "missing #endif" );
				idParser::PopIndent( indent );
			}
			changedScript = 1;
		}
		// if this was the initial script
		if ( !idParser::scriptstack->next ) {
			return false;
		}
		// remove the script and return to the previous one
		script = idParser::scriptstack;
		idParser::scriptstack = idParser::scriptstack->next;
		delete script;
	}
	// copy the already available token
	*token = idParser::tokens;
	// remove the token from the source
	t = idParser::tokens;
	idParser::tokens = idParser::tokens->next;
	delete t;
	return true;
}

/*
================
idParser::UnreadSourceToken
================
*/
int idParser::UnreadSourceToken( idToken *token ) {
	idToken *t;

	t = new idToken( token );
	t->next = idParser::tokens;
	idParser::tokens = t;
	return true;
}

/*
================
idParser::ReadDefineParms
================
*/
int idParser::ReadDefineParms(
	define_t *define, tokenList_t *parms, int maxparms ) {
	define_t *newdefine;
	idToken   token;
	int       done, lastcomma, numparms, indent;

	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "define '%s' missing parameters", define->name );
		return false;
	}

	if ( define->numparms > maxparms ) {
		idParser::Error( "define with more than %d parameters", maxparms );
		return false;
	}

	// if no leading "("
	if ( token != "(" ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error( "define '%s' missing parameters", define->name );
		return false;
	}
	// read the define parameters
	for ( done = 0, numparms = 0, indent = 1; !done; ) {
		if ( numparms >= maxparms ) {
			idParser::Error(
				"define '%s' with too many parameters", define->name );
			return false;
		}
		lastcomma = 1;
		while ( !done ) {
			if ( !idParser::ReadSourceToken( &token ) ) {
				idParser::Error( "define '%s' incomplete", define->name );
				return false;
			}

			if ( token == "," ) {
				if ( indent <= 1 ) {
					if ( lastcomma ) {
						idParser::Warning( "too many comma's" );
					}
					if ( numparms >= define->numparms ) {
						idParser::Warning( "too many define parameters" );
					}
					lastcomma = 1;
					break;
				}
			} else if ( token == "(" ) {
				indent++;
			} else if ( token == ")" ) {
				indent--;
				if ( indent <= 0 ) {
					if ( !parms[define->numparms - 1].first ) {
						idParser::Warning( "too few define parameters" );
					}
					done = 1;
					break;
				}
			} else if ( token.type == TT_NAME ) {
				newdefine =
					FindHashedDefine( idParser::definehash, token.c_str() );
				if ( newdefine ) {
					if ( !idParser::ExpandDefineIntoSource(
							 &token, newdefine ) ) {
						return false;
					}
					continue;
				}
			}

			lastcomma = 0;

			if ( numparms < define->numparms ) {
				parms[numparms].Append( token );
			}
		}
		numparms++;
	}
	return true;
}

/*
================
idParser::StringizeTokens
================
*/
int idParser::StringizeTokens( idToken *tokens, idToken *token ) {
	idToken *t;

	token->type = TT_STRING;
	token->whiteSpaceStart_p = nullptr;
	token->whiteSpaceEnd_p = nullptr;
	( *token ) = "";
	for ( t = tokens; t; t = t->next ) {
		token->Append( t->c_str() );
	}
	return true;
}

/*
================
idParser::MergeTokens
================
*/
int idParser::MergeTokens( idToken *t1, idToken *t2 ) {
	// merging of a name with a name or number
	if ( t1->type == TT_NAME
		&& ( t2->type == TT_NAME
			|| ( t2->type == TT_NUMBER && !( t2->subtype & TT_FLOAT ) ) ) ) {
		t1->Append( t2->c_str() );
		return true;
	}
	// merging of two strings
	if ( t1->type == TT_STRING && t2->type == TT_STRING ) {
		t1->Append( t2->c_str() );
		return true;
	}
	// merging of two numbers
	if ( t1->type == TT_NUMBER && t2->type == TT_NUMBER
		&& !( t1->subtype & ( TT_HEX | TT_BINARY ) )
		&& !( t2->subtype & ( TT_HEX | TT_BINARY ) )
		&& ( !( t1->subtype & TT_FLOAT ) || !( t2->subtype & TT_FLOAT ) ) ) {
		t1->Append( t2->c_str() );
		return true;
	}

	return false;
}

/*
================
idParser::AddBuiltinDefines
================
*/
void idParser::AddBuiltinDefines() {
	int       i;
	define_t *define;

	AllocDefineHash();

	struct builtin {
		const char *string;
		int         id;
	} builtin[] = {
		{ "__LINE__", BUILTIN_LINE },
		{ "__FILE__", BUILTIN_FILE },
		{ "__DATE__", BUILTIN_DATE },
		{ "__TIME__", BUILTIN_TIME },
		{ "__STDC__", BUILTIN_STDC },
		{ nullptr, 0 },
	};

	for ( i = 0; builtin[i].string; i++ ) {
		define = (define_t *)Mem_Alloc(
			sizeof( define_t ) + strlen( builtin[i].string ) + 1 );
		define->name = (char *)define + sizeof( define_t );
		strcpy( define->name, builtin[i].string );
		define->flags = DEFINE_FIXED;
		define->builtin = builtin[i].id;
		define->numparms = 0;
		define->parms = nullptr;
		define->tokens = nullptr;
		// add the define to the source
		AddDefineToHash( define, idParser::definehash );
	}
}

/*
================
idParser::ExpandBuiltinDefine
================
*/
int idParser::ExpandBuiltinDefine( idToken *deftoken, define_t *define,
	idToken **firsttoken, idToken **lasttoken ) {
	idToken  *token;
	ID_TIME_T t = time( nullptr );
	struct tm ts = {};
	char      buf[64];

	localtime_r( &t, &ts );

	token = new idToken( deftoken );
	switch ( define->builtin ) {
		case BUILTIN_LINE: {
			sprintf( buf, "%d", deftoken->line );
			( *token ) = buf;
			token->intvalue = deftoken->line;
			token->floatvalue = deftoken->line;
			token->type = TT_NUMBER;
			token->subtype = TT_DECIMAL | TT_INTEGER | TT_VALUESVALID;
			token->line = deftoken->line;
			token->linesCrossed = deftoken->linesCrossed;
			token->flags = 0;
			*firsttoken = token;
			*lasttoken = token;
			break;
		}
		case BUILTIN_FILE: {
			( *token ) = idParser::scriptstack->GetFileName();
			token->type = TT_NAME;
			token->subtype = token->Length();
			token->line = deftoken->line;
			token->linesCrossed = deftoken->linesCrossed;
			token->flags = 0;
			*firsttoken = token;
			*lasttoken = token;
			break;
		}
		case BUILTIN_DATE: {
			strftime( buf, sizeof( buf ), "\"%b %d %Y\"", &ts );
			( *token ) = buf;
			token->type = TT_STRING;
			token->subtype = token->Length();
			token->line = deftoken->line;
			token->linesCrossed = deftoken->linesCrossed;
			token->flags = 0;
			*firsttoken = token;
			*lasttoken = token;
			break;
		}
		case BUILTIN_TIME: {
			strftime( buf, sizeof( buf ), "\"%H:%M:%S\"", &ts );
			( *token ) = buf;
			token->type = TT_STRING;
			token->subtype = token->Length();
			token->line = deftoken->line;
			token->linesCrossed = deftoken->linesCrossed;
			token->flags = 0;
			*firsttoken = token;
			*lasttoken = token;
			break;
		}
		case BUILTIN_STDC: {
			idParser::Warning( "__STDC__ not supported\n" );
			delete token;
			*firsttoken = nullptr;
			*lasttoken = nullptr;
			break;
		}
		default: {
			delete token;
			*firsttoken = nullptr;
			*lasttoken = nullptr;
			break;
		}
	}
	return true;
}

/*
================
idParser::ExpandDefine
================
*/
int idParser::ExpandDefine( idToken *deftoken, define_t *define,
	idToken **firsttoken, idToken **lasttoken ) {
	tokenList_t parms[MAX_DEFINEPARMS], expanded;
	idToken    *dt, *pt, *t, *t1, *t2, token;
	int         parmnum;

	// the defines stand for each other
	if ( deftoken->numExpansions >= MAX_DEFINE_EXPANSIONS ) {
		idParser::Error( "define '%s' never ends", define->name );
		return false;
	}
	// if it is a builtin define
	if ( define->builtin ) {
		return idParser::ExpandBuiltinDefine(
			deftoken, define, firsttoken, lasttoken );
	}
	// if the define has parameters
	if ( define->numparms ) {
		if ( !idParser::ReadDefineParms( define, parms, MAX_DEFINEPARMS ) ) {
			return false;
		}
	}
	// create a list with tokens of the expanded define
	for ( dt = define->tokens; dt; dt = dt->next ) {
		parmnum = -1;
		// if the token is a name, it could be a define parameter
		if ( dt->type == TT_NAME ) {
			parmnum = FindDefineParm( define, dt->c_str() );
		}
		// if it is a define parameter
		if ( parmnum >= 0 ) {
			for ( pt = parms[parmnum].first; pt; pt = pt->next ) {
				expanded.Append( *pt );
			}
		} else {
			// if stringizing operator
			if ( ( *dt ) == "#" ) {
				// the stringizing operator must be followed by a define
				// parameter
				if ( dt->next ) {
					parmnum = FindDefineParm( define, dt->next->c_str() );
				} else {
					parmnum = -1;
				}

				if ( parmnum >= 0 ) {
					// step over the stringizing operator
					dt = dt->next;
					// stringize the define parameter tokens
					if ( !idParser::StringizeTokens(
							 parms[parmnum].first, &token ) ) {
						idParser::Error( "can't stringize tokens" );
						return false;
					}
				} else {
					idParser::Warning(
						"stringizing operator without define parameter" );
					continue;
				}
			} else {
				token = *dt;
			}
			// the token being read from the define list should use the line
			// number of the original file, not the header file
			token.line = deftoken->line;
			expanded.Append( token );
		}
	}
	// check for the merging operator
	for ( t = expanded.first; t; ) {
		if ( t->next ) {
			// if the merging operator
			if ( ( *t->next ) == "##" ) {
				t1 = t;
				t2 = t->next->next;
				if ( t2 ) {
					if ( !idParser::MergeTokens( t1, t2 ) ) {
						idParser::Error( "can't merge '%s' with '%s'",
							t1->c_str(), t2->c_str() );
						return false;
					}
					delete t1->next;
					t1->next = t2->next;
					if ( t2 == expanded.last ) {
						expanded.last = t1;
					}
					delete t2;
					continue;
				}
			}
		}
		t = t->next;
	}
	for ( t = expanded.first; t; t = t->next ) {
		t->numExpansions = Max( t->numExpansions, deftoken->numExpansions + 1 );
	}
	// store the first and last token of the list
	*firsttoken = std::exchange( expanded.first, nullptr );
	*lasttoken = expanded.last;

	return true;
}

/*
================
idParser::ExpandDefineIntoSource
================
*/
int idParser::ExpandDefineIntoSource( idToken *deftoken, define_t *define ) {
	idToken *firsttoken, *lasttoken;

	if ( !idParser::ExpandDefine(
			 deftoken, define, &firsttoken, &lasttoken ) ) {
		return false;
	}
	// if the define is not empty
	if ( firsttoken && lasttoken ) {
		firsttoken->linesCrossed += deftoken->linesCrossed;
		lasttoken->next = idParser::tokens;
		idParser::tokens = firsttoken;
	}
	return true;
}

/*
================
idParser::ReadLine

reads a token from the current line, continues reading on the next
line only if a backslash '\' is found
================
*/
int idParser::ReadLine( idToken *token ) {
	int crossline;

	crossline = 0;
	do {
		if ( !idParser::ReadSourceToken( token ) ) {
			return false;
		}

		if ( token->linesCrossed > crossline ) {
			idParser::UnreadSourceToken( token );
			return false;
		}
		crossline = 1;
	} while ( ( *token ) == "\\" );
	return true;
}

/*
================
idParser::Directive_include
================
*/
int idParser::Directive_include() {
	idLexer *script;
	idToken  token;
	idStr    path;

	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "#include without file name" );
		return false;
	}
	if ( token.linesCrossed > 0 ) {
		idParser::Error( "#include without file name" );
		return false;
	}
	if ( token.type == TT_STRING ) {
		script = new idLexer;
		// try relative to the current file. A file that was loaded has a whole
		// path of the OS for a name, and the game's file system finds nothing
		// by one: it would only complain about capital letters in it
		path = scriptstack->GetFileName();
		const bool isFindable = OSPath || path[0] != '/';
		path.StripFilename();
		path += "/";
		path += token;
		if ( !isFindable || !script->LoadFile( path, OSPath ) ) {
			// try absolute path
			path = token;
			if ( !script->LoadFile( path, OSPath ) ) {
				// try from the include path
				path = includepath + token;
				if ( !script->LoadFile( path, OSPath ) ) {
					delete script;
					script = nullptr;
				}
			}
		}
	} else if ( token.type == TT_PUNCTUATION && token == "<" ) {
		path.Empty();
		while ( idParser::ReadSourceToken( &token ) ) {
			if ( token.linesCrossed > 0 ) {
				idParser::UnreadSourceToken( &token );
				break;
			}
			if ( token.type == TT_PUNCTUATION && token == ">" ) {
				break;
			}
			path += token;
		}
		if ( token != ">" ) {
			idParser::Warning( "#include missing trailing >" );
		}
		if ( !path.Length() ) {
			idParser::Error( "#include without file name between < >" );
			return false;
		}
		if ( idParser::flags & LEXFL_NOBASEINCLUDES ) {
			return true;
		}
		script = new idLexer;
		if ( !script->LoadFile( includepath + path, OSPath ) ) {
			delete script;
			script = nullptr;
		}
	} else {
		idParser::Error( "#include without file name" );
		return false;
	}
	if ( !script ) {
		idParser::Error( "file '%s' not found", path.c_str() );
		return false;
	}
	script->SetFlags( idParser::flags );
	script->SetPunctuations( idParser::punctuations );
	idParser::PushScript( script );
	return true;
}

/*
================
idParser::Directive_undef
================
*/
int idParser::Directive_undef() {
	idToken   token;
	define_t *define, *lastdefine;
	int       hash;

	//
	if ( !idParser::ReadLine( &token ) ) {
		idParser::Error( "undef without name" );
		return false;
	}
	if ( token.type != TT_NAME ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error( "expected name but found '%s'", token.c_str() );
		return false;
	}

	hash = PC_NameHash( token.c_str() );
	for ( lastdefine = nullptr, define = idParser::definehash[hash]; define;
		define = define->hashnext ) {
		if ( !strcmp( define->name, token.c_str() ) ) {
			if ( define->flags & DEFINE_FIXED ) {
				idParser::Warning( "can't undef '%s'", token.c_str() );
			} else {
				if ( lastdefine ) {
					lastdefine->hashnext = define->hashnext;
				} else {
					idParser::definehash[hash] = define->hashnext;
				}
				FreeDefine( define );
			}
			break;
		}
		lastdefine = define;
	}
	return true;
}

/*
================
idParser::Directive_define
================
*/
int idParser::Directive_define() {
	idToken   token, *last = nullptr;
	define_t *define;

	if ( !idParser::ReadLine( &token ) ) {
		idParser::Error( "#define without name" );
		return false;
	}
	if ( token.type != TT_NAME ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error(
			"expected name after #define, found '%s'", token.c_str() );
		return false;
	}
	// check if the define already exists
	define = FindHashedDefine( idParser::definehash, token.c_str() );
	if ( define ) {
		if ( define->flags & DEFINE_FIXED ) {
			idParser::Error( "can't redefine '%s'", token.c_str() );
			return false;
		}
		idParser::Warning( "redefinition of '%s'", token.c_str() );
		// unread the define name before executing the #undef directive
		idParser::UnreadSourceToken( &token );
		if ( !idParser::Directive_undef() ) {
			return false;
		}
	}
	// allocate define
	define =
		(define_t *)Mem_ClearedAlloc( sizeof( define_t ) + token.Length() + 1 );
	define->name = (char *)define + sizeof( define_t );
	strcpy( define->name, token.c_str() );
	// add the define to the source
	AddDefineToHash( define, idParser::definehash );
	// if nothing is defined, just return
	if ( !idParser::ReadLine( &token ) ) {
		return true;
	}
	// if it is a define with parameters
	if ( token.WhiteSpaceBeforeToken() == 0 && token == "(" ) {
		// read the define parameters
		if ( !idParser::CheckTokenString( ")" ) ) {
			while ( true ) {
				if ( !idParser::ReadLine( &token ) ) {
					idParser::Error( "expected define parameter" );
					return false;
				}
				// if it isn't a name
				if ( token.type != TT_NAME ) {
					idParser::Error( "invalid define parameter" );
					return false;
				}

				if ( FindDefineParm( define, token.c_str() ) >= 0 ) {
					idParser::Error( "two the same define parameters" );
					return false;
				}
				// add the define parm
				token.ClearTokenWhiteSpace();
				AppendToken( &define->parms, &last, token );
				define->numparms++;
				// read next token
				if ( !idParser::ReadLine( &token ) ) {
					idParser::Error( "define parameters not terminated" );
					return false;
				}

				if ( token == ")" ) {
					break;
				}
				// then it must be a comma
				if ( token != "," ) {
					idParser::Error( "define not terminated" );
					return false;
				}
			}
		}
		if ( !idParser::ReadLine( &token ) ) {
			return true;
		}
	}
	// read the defined stuff
	last = nullptr;
	do {
		if ( token.type == TT_NAME && token == define->name ) {
			token.flags |= TOKEN_FL_RECURSIVE_DEFINE;
			idParser::Warning( "recursive define (removed recursion)" );
		}
		token.ClearTokenWhiteSpace();
		AppendToken( &define->tokens, &last, token );
	} while ( idParser::ReadLine( &token ) );

	// check for merge operators at the beginning or end
	if ( *define->tokens == "##" || *last == "##" ) {
		idParser::Error( "define with misplaced ##" );
		return false;
	}
	return true;
}

/*
================
idParser::AddDefine
================
*/
int idParser::AddDefine( const char *string ) {
	define_t *define;

	define = DefineFromString( string );
	if ( !define ) {
		return false;
	}
	AllocDefineHash();
	AddDefineToHash( define, idParser::definehash );
	return true;
}

/*
================
idParser::AllocDefineHash

The global defines are in every source
================
*/
void idParser::AllocDefineHash() {
	if ( !definehash ) {
		definehash = (define_t **)Mem_ClearedAlloc(
			DEFINEHASHSIZE * sizeof( define_t * ) );
		AddGlobalDefinesToSource();
	}
}

/*
================
idParser::AddGlobalDefinesToSource
================
*/
void idParser::AddGlobalDefinesToSource() {
	define_t *define, *newdefine;

	for ( define = globaldefines; define; define = define->next ) {
		newdefine = CopyDefine( define );
		AddDefineToHash( newdefine, idParser::definehash );
	}
}

/*
================
idParser::Directive_if_def
================
*/
int idParser::Directive_if_def( int type ) {
	idToken   token;
	define_t *d;
	int       skip;

	if ( !idParser::ReadLine( &token ) ) {
		idParser::Error( "#ifdef without name" );
		return false;
	}
	if ( token.type != TT_NAME ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error(
			"expected name after #ifdef, found '%s'", token.c_str() );
		return false;
	}
	d = FindHashedDefine( idParser::definehash, token.c_str() );
	skip = ( type == INDENT_IFDEF ) == ( d == nullptr );
	idParser::PushIndent( type, skip );
	return true;
}

/*
================
idParser::Directive_ifdef
================
*/
int idParser::Directive_ifdef() {
	return idParser::Directive_if_def( INDENT_IFDEF );
}

/*
================
idParser::Directive_ifndef
================
*/
int idParser::Directive_ifndef() {
	return idParser::Directive_if_def( INDENT_IFNDEF );
}

/*
================
idParser::Directive_else
================
*/
int idParser::Directive_else() {
	indent_t indent;

	if ( !idParser::PopIndent( indent ) ) {
		idParser::Error( "misplaced #else" );
		return false;
	}
	if ( indent.type == INDENT_ELSE ) {
		idParser::Error( "#else after #else" );
		return false;
	}
	idParser::PushIndent( INDENT_ELSE, indent.taken );
	return true;
}

/*
================
idParser::Directive_endif
================
*/
int idParser::Directive_endif() {
	indent_t indent;

	if ( !idParser::PopIndent( indent ) ) {
		idParser::Error( "misplaced #endif" );
		return false;
	}
	return true;
}

/*
================
idParser::expression_t

The values and the operators between them, in the order of the text
================
*/
struct idParser::expression_t {
	struct value_t {
		int    intvalue;
		double floatvalue;
	};
	struct operator_t {
		int op;
		int priority;
		int parentheses; // how deep in parentheses it is
		bool IsUnary() const { return op == P_LOGIC_NOT || op == P_BIN_NOT; }
	};

	static const int MAX_VALUES = 64;
	static const int MAX_OPERATORS = 64;

	idStaticList<value_t, MAX_VALUES>       values;
	idStaticList<operator_t, MAX_OPERATORS> operators;

	bool integer; // else float

	// what was in front of a ?, until the :
	bool    gotCondition = false;
	value_t condition = {};
};

/*
================
PC_OperatorPriority
================
*/
static int PC_OperatorPriority( int op ) {
	switch ( op ) {
		case P_MUL: return 15;
		case P_DIV: return 15;
		case P_MOD: return 15;
		case P_ADD: return 14;
		case P_SUB: return 14;

		case P_LOGIC_AND: return 7;
		case P_LOGIC_OR: return 6;
		case P_LOGIC_GEQ: return 12;
		case P_LOGIC_LEQ: return 12;
		case P_LOGIC_EQ: return 11;
		case P_LOGIC_UNEQ: return 11;

		case P_LOGIC_NOT: return 16;
		case P_LOGIC_GREATER: return 12;
		case P_LOGIC_LESS: return 12;

		case P_RSHIFT: return 13;
		case P_LSHIFT: return 13;

		case P_BIN_AND: return 10;
		case P_BIN_OR: return 8;
		case P_BIN_XOR: return 9;
		case P_BIN_NOT: return 16;

		case P_COLON: return 5;
		case P_QUESTIONMARK: return 5;
	}

	return 0; // not an operator
}

/*
================
PC_IsIntegerOperator
================
*/
static bool PC_IsIntegerOperator( int op ) {
	switch ( op ) {
		case P_BIN_NOT:
		case P_MOD:
		case P_RSHIFT:
		case P_LSHIFT:
		case P_BIN_AND:
		case P_BIN_OR:
		case P_BIN_XOR: return true;
	}

	return false;
}

/*
================
idParser::ScanExpression

Splits the tokens into values and operators
================
*/
bool idParser::ScanExpression(
	idToken *tokens, expression_t &expression, bool integer ) {
	int  parentheses = 0;
	bool lastwasvalue = false;
	bool negativevalue = false;

	expression.integer = integer;

	for ( idToken *t = tokens; t; t = t->next ) {
		if ( expression.values.Num() == expression_t::MAX_VALUES ) {
			idParser::Error( "out of value space\n" );
			return false;
		}
		if ( expression.operators.Num() == expression_t::MAX_OPERATORS ) {
			idParser::Error( "out of operator space\n" );
			return false;
		}

		switch ( t->type ) {
			case TT_NAME: {
				if ( lastwasvalue || negativevalue ) {
					idParser::Error( "syntax error in #if/#elif" );
					return false;
				}
				if ( *t != "defined" ) {
					idParser::Error(
						"undefined name '%s' in #if/#elif", t->c_str() );
					return false;
				}

				t = t->next;
				const bool brace = t && *t == "(";
				if ( brace ) {
					t = t->next;
				}
				if ( !t || t->type != TT_NAME ) {
					idParser::Error( "defined() without name in #if/#elif" );
					return false;
				}

				const int isDefined =
					FindHashedDefine( definehash, t->c_str() ) != nullptr;
				expression.values.Append( { isDefined, (double)isDefined } );
				lastwasvalue = true;

				if ( brace ) {
					t = t->next;
					if ( !t || *t != ")" ) {
						idParser::Error( "defined missing ) in #if/#elif" );
						return false;
					}
				}
				break;
			}
			case TT_NUMBER: {
				if ( lastwasvalue ) {
					idParser::Error( "syntax error in #if/#elif" );
					return false;
				}

				if ( negativevalue ) {
					expression.values.Append(
						{ (int)( 0 - t->GetUnsignedIntValue() ),
							-t->GetFloatValue() } );
				} else {
					expression.values.Append(
						{ t->GetIntValue(), t->GetFloatValue() } );
				}
				lastwasvalue = true;
				negativevalue = false;
				break;
			}
			case TT_PUNCTUATION: {
				if ( negativevalue ) {
					idParser::Error( "misplaced minus sign in #if/#elif" );
					return false;
				}
				if ( t->subtype == P_PARENTHESESOPEN ) {
					parentheses++;
					break;
				}
				if ( t->subtype == P_PARENTHESESCLOSE ) {
					parentheses--;
					if ( parentheses < 0 ) {
						idParser::Error( "too many ) in #if/#elsif" );
						return false;
					}
					break;
				}
				if ( t->subtype == P_SUB && !lastwasvalue ) {
					negativevalue = true;
					break;
				}

				const expression_t::operator_t op = { t->subtype,
					PC_OperatorPriority( t->subtype ), parentheses };
				if ( !integer && PC_IsIntegerOperator( op.op ) ) {
					idParser::Error( "illigal operator '%s' on floating "
									 "point operands\n",
						t->c_str() );
					return false;
				}
				if ( op.priority == 0 ) {
					idParser::Error(
						"invalid operator '%s' in #if/#elif", t->c_str() );
					return false;
				}
				if ( op.IsUnary() && lastwasvalue ) {
					idParser::Error( "! or ~ after value in #if/#elif" );
					return false;
				}
				if ( !op.IsUnary() && !lastwasvalue ) {
					idParser::Error(
						"operator '%s' after operator in #if/#elif",
						t->c_str() );
					return false;
				}

				expression.operators.Append( op );
				lastwasvalue = false;
				break;
			}
			default: {
				idParser::Error( "unknown '%s' in #if/#elif", t->c_str() );
				return false;
			}
		}
	}

	if ( !lastwasvalue ) {
		idParser::Error( "trailing operator in #if/#elif" );
		return false;
	}
	if ( parentheses ) {
		idParser::Error( "too many ( in #if/#elif" );
		return false;
	}
	return true;
}

/*
================
idParser::ApplyOperator

Puts the result in the value at the index. A binary operator takes the one
after it as well
================
*/
bool idParser::ApplyOperator( expression_t &expression, int op, int index ) {
	auto &v1 = expression.values[index];
	auto &v2 = expression.values[Min( index + 1, expression.values.Num() - 1 )];

	// integers wrap around when they are too large
	const int64_t i1 = v1.intvalue;
	const int64_t i2 = v2.intvalue;
	double       &f1 = v1.floatvalue;
	const double  f2 = v2.floatvalue;

	switch ( op ) {
		case P_LOGIC_NOT:
			v1.intvalue = !i1;
			f1 = !f1;
			break;
		case P_BIN_NOT: v1.intvalue = (int)~i1; break;
		case P_MUL:
			v1.intvalue = (int)( i1 * i2 );
			f1 *= f2;
			break;
		case P_DIV:
			if ( expression.integer ? i2 == 0 : f2 == 0.0 ) {
				idParser::Error( "divide by zero in #if/#elif\n" );
				return false;
			}
			if ( expression.integer ) {
				v1.intvalue = (int)( i1 / i2 );
			} else {
				f1 /= f2;
			}
			break;
		case P_MOD:
			if ( i2 == 0 ) {
				idParser::Error( "divide by zero in #if/#elif\n" );
				return false;
			}
			v1.intvalue = (int)( i1 % i2 );
			break;
		case P_ADD:
			v1.intvalue = (int)( i1 + i2 );
			f1 += f2;
			break;
		case P_SUB:
			v1.intvalue = (int)( i1 - i2 );
			f1 -= f2;
			break;
		case P_LOGIC_AND:
			v1.intvalue = i1 && i2;
			f1 = f1 && f2;
			break;
		case P_LOGIC_OR:
			v1.intvalue = i1 || i2;
			f1 = f1 || f2;
			break;
		case P_LOGIC_GEQ:
			v1.intvalue = i1 >= i2;
			f1 = f1 >= f2;
			break;
		case P_LOGIC_LEQ:
			v1.intvalue = i1 <= i2;
			f1 = f1 <= f2;
			break;
		case P_LOGIC_EQ:
			v1.intvalue = i1 == i2;
			f1 = f1 == f2;
			break;
		case P_LOGIC_UNEQ:
			v1.intvalue = i1 != i2;
			f1 = f1 != f2;
			break;
		case P_LOGIC_GREATER:
			v1.intvalue = i1 > i2;
			f1 = f1 > f2;
			break;
		case P_LOGIC_LESS:
			v1.intvalue = i1 < i2;
			f1 = f1 < f2;
			break;

		// only the low 5 bits count for a shift, like on x86
		case P_RSHIFT: v1.intvalue = (int)( i1 >> ( i2 & 31 ) ); break;
		case P_LSHIFT: v1.intvalue = (int)( i1 << ( i2 & 31 ) ); break;
		case P_BIN_AND: v1.intvalue = (int)( i1 & i2 ); break;
		case P_BIN_OR: v1.intvalue = (int)( i1 | i2 ); break;
		case P_BIN_XOR: v1.intvalue = (int)( i1 ^ i2 ); break;
		case P_QUESTIONMARK:
			if ( expression.gotCondition ) {
				idParser::Error( "? after ? in #if/#elif" );
				return false;
			}
			expression.condition = v1;
			expression.gotCondition = true;

			// what is after the ? takes the place of the condition
			v1 = v2;
			break;
		case P_COLON:
			if ( !expression.gotCondition ) {
				idParser::Error( ": without ? in #if/#elif" );
				return false;
			}
			if ( expression.integer ? !expression.condition.intvalue
									: !expression.condition.floatvalue ) {
				v1 = v2;
			}
			expression.gotCondition = false;
			break;
	}
	return true;
}

/*
================
idParser::EvaluateTokens
================
*/
bool idParser::EvaluateTokens(
	idToken *tokens, int *intvalue, double *floatvalue, bool integer ) {
	expression_t expression;

	if ( !ScanExpression( tokens, expression, integer ) ) {
		return false;
	}

	auto &operators = expression.operators;
	auto &values = expression.values;

	while ( operators.Num() ) {
		int o = 0;
		int v = 0;

		// find an operator that goes before the one after it
		for ( ; o + 1 < operators.Num(); o++ ) {
			const auto &current = operators[o];
			const auto &next = operators[o + 1];

			if ( current.parentheses > next.parentheses
				|| ( current.parentheses == next.parentheses
					&& current.priority >= next.priority ) ) {
				break;
			}
			if ( !current.IsUnary() ) {
				v++;
			}
		}

		const auto op = operators[o];
		if ( !ApplyOperator( expression, op.op, v ) ) {
			return false;
		}
		if ( !op.IsUnary() ) {
			values.RemoveIndex( v + 1 );
		}
		operators.RemoveIndex( o );
	}

	if ( intvalue ) {
		*intvalue = values[0].intvalue;
	}
	if ( floatvalue ) {
		*floatvalue = values[0].floatvalue;
	}
	return true;
}

/*
================
idParser::AppendOperand

Adds a token to an expression, or puts what a define stands for back into the
source. The name after "defined" stays a name.
================
*/
bool idParser::AppendOperand(
	tokenList_t &expression, idToken &token, bool &defined, bool dollar ) {
	if ( token.type == TT_NAME ) {
		if ( defined || token == "defined" ) {
			defined = !defined;
			expression.Append( token );
			return true;
		}

		// then it must be a define
		define_t *define = FindHashedDefine( definehash, token.c_str() );
		if ( !define ) {
			const char *text = "can't Evaluate '%s', not defined";
			if ( dollar ) {
				idParser::Warning( text, token.c_str() );
			} else {
				idParser::Error( text, token.c_str() );
			}
			return false;
		}
		return ExpandDefineIntoSource( &token, define );
	}

	if ( token.type == TT_NUMBER || token.type == TT_PUNCTUATION ) {
		expression.Append( token );
		return true;
	}

	idParser::Error( "can't Evaluate '%s'", token.c_str() );
	return false;
}

/*
================
idParser::Evaluate

The value of the rest of the line
================
*/
int idParser::Evaluate( int *intvalue, double *floatvalue, bool integer ) {
	tokenList_t expression;
	idToken     token;
	bool        defined = false;

	if ( intvalue ) {
		*intvalue = 0;
	}
	if ( floatvalue ) {
		*floatvalue = 0;
	}

	if ( !idParser::ReadLine( &token ) ) {
		idParser::Error( "no value after #if/#elif" );
		return false;
	}
	do {
		if ( !AppendOperand( expression, token, defined, false ) ) {
			return false;
		}
	} while ( idParser::ReadLine( &token ) );

	return EvaluateTokens( expression.first, intvalue, floatvalue, integer );
}

/*
================
idParser::DollarEvaluate

The value of what is in the parentheses that follow
================
*/
int idParser::DollarEvaluate(
	int *intvalue, double *floatvalue, bool integer ) {
	tokenList_t expression;
	idToken     token;
	bool        defined = false;
	int         indent = 1;

	if ( intvalue ) {
		*intvalue = 0;
	}
	if ( floatvalue ) {
		*floatvalue = 0;
	}

	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "no leading ( after $evalint/$evalfloat" );
		return false;
	}
	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "nothing to Evaluate" );
		return false;
	}
	do {
		if ( token.type == TT_PUNCTUATION ) {
			if ( token == "(" ) {
				indent++;
			} else if ( token == ")" ) {
				indent--;
			}
			if ( indent <= 0 ) {
				break;
			}
		}
		if ( !AppendOperand( expression, token, defined, true ) ) {
			return false;
		}
	} while ( idParser::ReadSourceToken( &token ) );

	return EvaluateTokens( expression.first, intvalue, floatvalue, integer );
}

/*
================
idParser::SkipLine
================
*/
void idParser::SkipLine() {
	idToken token;

	while ( idParser::ReadLine( &token ) ) {}
}

/*
================
idParser::Directive_elif
================
*/
int idParser::Directive_elif() {
	indent_t indent;
	int      value = 0;

	if ( !idParser::PopIndent( indent ) || indent.type == INDENT_ELSE ) {
		idParser::Error( "misplaced #elif" );
		return false;
	}
	// names may be undefined in a condition that doesn't matter
	if ( indent.taken || idParser::skip > 0 ) {
		SkipLine();
	} else if ( !idParser::Evaluate( &value, nullptr, true ) ) {
		return false;
	}
	idParser::PushIndent( INDENT_ELIF, value == 0, indent.taken );
	return true;
}

/*
================
idParser::Directive_if
================
*/
int idParser::Directive_if() {
	int value = 0;

	if ( idParser::skip > 0 ) {
		SkipLine();
	} else if ( !idParser::Evaluate( &value, nullptr, true ) ) {
		return false;
	}
	idParser::PushIndent( INDENT_IF, value == 0 );
	return true;
}

/*
================
idParser::Directive_line
================
*/
int idParser::Directive_line() {
	idParser::Error( "#line directive not supported" );
	SkipLine();
	return true;
}

/*
================
idParser::Directive_error
================
*/
int idParser::Directive_error() {
	idToken token;

	if ( !idParser::ReadLine( &token ) || token.type != TT_STRING ) {
		idParser::Error( "#error without string" );
		return false;
	}
	idParser::Error( "#error: %s", token.c_str() );
	return true;
}

/*
================
idParser::Directive_warning
================
*/
int idParser::Directive_warning() {
	idToken token;

	if ( !idParser::ReadLine( &token ) || token.type != TT_STRING ) {
		idParser::Warning( "#warning without string" );
		return false;
	}
	idParser::Warning( "#warning: %s", token.c_str() );
	return true;
}

/*
================
idParser::Directive_pragma
================
*/
int idParser::Directive_pragma() {
	idParser::Warning( "#pragma directive not supported" );
	SkipLine();
	return true;
}

/*
================
idParser::UnreadSignToken
================
*/
void idParser::UnreadSignToken() {
	idToken token;

	token = "-";
	token.line = idParser::scriptstack->GetLineNum();
	token.type = TT_PUNCTUATION;
	token.subtype = P_SUB;
	idParser::UnreadSourceToken( &token );
}

/*
================
idParser::UnreadIntValue

Tokens of numbers have no sign, a minus goes in front
================
*/
void idParser::UnreadIntValue( int value ) {
	const unsigned int magnitude = value < 0 ? 0u - value : value;
	idToken            token;

	token = va( "%u", magnitude );
	token.line = idParser::scriptstack->GetLineNum();
	token.type = TT_NUMBER;
	token.subtype = TT_INTEGER | TT_LONG | TT_DECIMAL | TT_VALUESVALID;
	token.intvalue = magnitude;
	token.floatvalue = magnitude;
	idParser::UnreadSourceToken( &token );
	if ( value < 0 ) {
		idParser::UnreadSignToken();
	}
}

/*
================
idParser::UnreadFloatValue

The text of the token has two digits, for GUIs that show it. The value has
them all
================
*/
void idParser::UnreadFloatValue( double value ) {
	const double magnitude = fabs( value );
	idToken      token;

	token = va( "%1.2f", magnitude );
	token.line = idParser::scriptstack->GetLineNum();
	token.type = TT_NUMBER;
	token.subtype = TT_FLOAT | TT_LONG | TT_DECIMAL | TT_VALUESVALID;
	token.intvalue = magnitude < UINT_MAX ? (unsigned int)magnitude : 0;
	token.floatvalue = magnitude;
	idParser::UnreadSourceToken( &token );
	if ( value < 0 ) {
		idParser::UnreadSignToken();
	}
}

/*
================
idParser::Directive_eval
================
*/
int idParser::Directive_eval() {
	int value;

	if ( !idParser::Evaluate( &value, nullptr, true ) ) {
		return false;
	}

	UnreadIntValue( value );
	return true;
}

/*
================
idParser::Directive_evalfloat
================
*/
int idParser::Directive_evalfloat() {
	double value;

	if ( !idParser::Evaluate( nullptr, &value, false ) ) {
		return false;
	}

	UnreadFloatValue( value );
	return true;
}

/*
================
idParser::ReadDirective
================
*/
int idParser::ReadDirective() {
	idToken token;

	// read the directive name
	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "found '#' without name" );
		return false;
	}
	// directive name must be on the same line
	if ( token.linesCrossed > 0 ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error( "found '#' at end of line" );
		return false;
	}
	// if if is a name
	if ( token.type == TT_NAME ) {
		if ( token == "if" ) {
			return idParser::Directive_if();
		} else if ( token == "ifdef" ) {
			return idParser::Directive_ifdef();
		} else if ( token == "ifndef" ) {
			return idParser::Directive_ifndef();
		} else if ( token == "elif" ) {
			return idParser::Directive_elif();
		} else if ( token == "else" ) {
			return idParser::Directive_else();
		} else if ( token == "endif" ) {
			return idParser::Directive_endif();
		} else if ( idParser::skip > 0 ) {
			SkipLine();
			return true;
		} else {
			if ( token == "include" ) {
				return idParser::Directive_include();
			} else if ( token == "define" ) {
				return idParser::Directive_define();
			} else if ( token == "undef" ) {
				return idParser::Directive_undef();
			} else if ( token == "line" ) {
				return idParser::Directive_line();
			} else if ( token == "error" ) {
				return idParser::Directive_error();
			} else if ( token == "warning" ) {
				return idParser::Directive_warning();
			} else if ( token == "pragma" ) {
				return idParser::Directive_pragma();
			} else if ( token == "eval" ) {
				return idParser::Directive_eval();
			} else if ( token == "evalfloat" ) {
				return idParser::Directive_evalfloat();
			}
		}
	}
	idParser::Error( "unknown precompiler directive '%s'", token.c_str() );
	return false;
}

/*
================
idParser::DollarDirective_evalint
================
*/
int idParser::DollarDirective_evalint() {
	int value;

	if ( !idParser::DollarEvaluate( &value, nullptr, true ) ) {
		return false;
	}

	UnreadIntValue( value );
	return true;
}

/*
================
idParser::DollarDirective_evalfloat
================
*/
int idParser::DollarDirective_evalfloat() {
	double value;

	if ( !idParser::DollarEvaluate( nullptr, &value, false ) ) {
		return false;
	}

	UnreadFloatValue( value );
	return true;
}

/*
================
idParser::ReadDollarDirective
================
*/
int idParser::ReadDollarDirective() {
	idToken token;

	// read the directive name
	if ( !idParser::ReadSourceToken( &token ) ) {
		idParser::Error( "found '$' without name" );
		return false;
	}
	// directive name must be on the same line
	if ( token.linesCrossed > 0 ) {
		idParser::UnreadSourceToken( &token );
		idParser::Error( "found '$' at end of line" );
		return false;
	}
	// if if is a name
	if ( token.type == TT_NAME ) {
		if ( token == "evalint" ) {
			return idParser::DollarDirective_evalint();
		} else if ( token == "evalfloat" ) {
			return idParser::DollarDirective_evalfloat();
		}
	}
	idParser::UnreadSourceToken( &token );
	return false;
}

/*
================
idParser::ReadToken
================
*/
int idParser::ReadToken( idToken *token ) {
	define_t *define;

	while ( true ) {
		if ( !idParser::ReadSourceToken( token ) ) {
			return false;
		}
		// check for precompiler directives
		if ( token->type == TT_PUNCTUATION && ( *token )[0] == '#'
			&& ( *token )[1] == '\0' ) {
			// read the precompiler directive
			if ( !idParser::ReadDirective() ) {
				return false;
			}
			continue;
		}
		// if skipping source because of conditional compilation
		if ( idParser::skip ) {
			continue;
		}
		// recursively concatenate strings that are behind each other still
		// resolving defines
		if ( token->type == TT_STRING
			&& !( idParser::scriptstack->GetFlags() & LEXFL_NOSTRINGCONCAT ) ) {
			idToken newtoken;
			if ( idParser::ReadToken( &newtoken ) ) {
				if ( newtoken.type == TT_STRING ) {
					token->Append( newtoken.c_str() );
				} else {
					idParser::UnreadSourceToken( &newtoken );
				}
			}
		}
		//
		if ( !( idParser::scriptstack->GetFlags()
				 & LEXFL_NODOLLARPRECOMPILE ) ) {
			// check for special precompiler directives
			if ( token->type == TT_PUNCTUATION && ( *token )[0] == '$'
				&& ( *token )[1] == '\0' ) {
				// read the precompiler directive
				if ( idParser::ReadDollarDirective() ) {
					continue;
				}
			}
		}
		// if the token is a name
		if ( token->type == TT_NAME
			&& !( token->flags & TOKEN_FL_RECURSIVE_DEFINE ) ) {
			// check if the name is a define macro
			define = FindHashedDefine( idParser::definehash, token->c_str() );
			// if it is a define macro
			if ( define ) {
				// expand the defined macro
				if ( !idParser::ExpandDefineIntoSource( token, define ) ) {
					return false;
				}
				continue;
			}
		}
		// found a token
		return true;
	}
}

/*
================
idParser::ExpectTokenString
================
*/
int idParser::ExpectTokenString( const char *string ) {
	idToken token;

	if ( !idParser::ReadToken( &token ) ) {
		idParser::Error( "couldn't find expected '%s'", string );
		return false;
	}

	if ( token != string ) {
		idParser::Error(
			"expected '%s' but found '%s'", string, token.c_str() );
		return false;
	}
	return true;
}

/*
================
idParser::ExpectTokenType
================
*/
int idParser::ExpectTokenType( int type, int subtype, idToken *token ) {
	idStr str;

	if ( !idParser::ReadToken( token ) ) {
		idParser::Error( "couldn't read expected token" );
		return 0;
	}

	if ( token->type != type ) {
		switch ( type ) {
			case TT_STRING: str = "string"; break;
			case TT_LITERAL: str = "literal"; break;
			case TT_NUMBER: str = "number"; break;
			case TT_NAME: str = "name"; break;
			case TT_PUNCTUATION: str = "punctuation"; break;
			default: str = "unknown type"; break;
		}
		idParser::Error(
			"expected a %s but found '%s'", str.c_str(), token->c_str() );
		return 0;
	}
	if ( token->type == TT_NUMBER ) {
		if ( ( token->subtype & subtype ) != subtype ) {
			str.Clear();
			if ( subtype & TT_DECIMAL ) {
				str = "decimal ";
			}
			if ( subtype & TT_HEX ) {
				str = "hex ";
			}
			if ( subtype & TT_OCTAL ) {
				str = "octal ";
			}
			if ( subtype & TT_BINARY ) {
				str = "binary ";
			}
			if ( subtype & TT_UNSIGNED ) {
				str += "unsigned ";
			}
			if ( subtype & TT_LONG ) {
				str += "long ";
			}
			if ( subtype & TT_FLOAT ) {
				str += "float ";
			}
			if ( subtype & TT_INTEGER ) {
				str += "integer ";
			}
			str.StripTrailing( ' ' );
			idParser::Error(
				"expected %s but found '%s'", str.c_str(), token->c_str() );
			return 0;
		}
	} else if ( token->type == TT_PUNCTUATION ) {
		if ( subtype < 0 ) {
			idParser::Error( "BUG: wrong punctuation subtype" );
			return 0;
		}
		if ( token->subtype != subtype ) {
			idParser::Error( "expected '%s' but found '%s'",
				scriptstack->GetPunctuationFromId( subtype ), token->c_str() );
			return 0;
		}
	}
	return 1;
}

/*
================
idParser::ExpectAnyToken
================
*/
int idParser::ExpectAnyToken( idToken *token ) {
	if ( !idParser::ReadToken( token ) ) {
		idParser::Error( "couldn't read expected token" );
		return false;
	} else {
		return true;
	}
}

/*
================
idParser::CheckTokenString
================
*/
int idParser::CheckTokenString( const char *string ) {
	idToken tok;

	if ( !ReadToken( &tok ) ) {
		return false;
	}
	// if the token is available
	if ( tok == string ) {
		return true;
	}

	UnreadSourceToken( &tok );
	return false;
}

/*
================
idParser::CheckTokenType
================
*/
int idParser::CheckTokenType( int type, int subtype, idToken *token ) {
	idToken tok;

	if ( !ReadToken( &tok ) ) {
		return false;
	}
	// if the type matches
	if ( tok.type == type && ( tok.subtype & subtype ) == subtype ) {
		*token = tok;
		return true;
	}

	UnreadSourceToken( &tok );
	return false;
}

/*
================
idParser::PeekTokenString
================
*/
int idParser::PeekTokenString( const char *string ) {
	idToken tok;

	if ( !ReadToken( &tok ) ) {
		return false;
	}

	UnreadSourceToken( &tok );

	// if the token is available
	if ( tok == string ) {
		return true;
	}
	return false;
}

/*
================
idParser::PeekTokenType
================
*/
int idParser::PeekTokenType( int type, int subtype, idToken *token ) {
	idToken tok;

	if ( !ReadToken( &tok ) ) {
		return false;
	}

	UnreadSourceToken( &tok );

	// if the type matches
	if ( tok.type == type && ( tok.subtype & subtype ) == subtype ) {
		*token = tok;
		return true;
	}
	return false;
}

/*
================
idParser::SkipUntilString
================
*/
int idParser::SkipUntilString( const char *string ) {
	idToken token;

	while ( idParser::ReadToken( &token ) ) {
		if ( token == string ) {
			return true;
		}
	}
	return false;
}

/*
================
idParser::SkipRestOfLine
================
*/
int idParser::SkipRestOfLine() {
	idToken token;

	while ( idParser::ReadToken( &token ) ) {
		if ( token.linesCrossed ) {
			idParser::UnreadSourceToken( &token );
			return true;
		}
	}
	return false;
}

/*
=================
idParser::SkipBracedSection

Skips until a matching close brace is found.
Internal brace depths are properly skipped.
=================
*/
int idParser::SkipBracedSection( bool parseFirstBrace ) {
	idToken token;
	int     depth;

	depth = parseFirstBrace ? 0 : 1;
	do {
		if ( !ReadToken( &token ) ) {
			return false;
		}
		if ( token.type == TT_PUNCTUATION ) {
			if ( token == "{" ) {
				depth++;
			} else if ( token == "}" ) {
				depth--;
			}
		}
	} while ( depth );
	return true;
}

/*
=================
idParser::ParseBracedSectionExact

The next token should be an open brace.
Parses until a matching close brace is found.
Maintains the exact formating of the braced section

  FIXME: what about precompilation ?
=================
*/
const char *idParser::ParseBracedSectionExact( idStr &out, int tabs ) {
	return scriptstack->ParseBracedSectionExact( out, tabs );
}

/*
=================
idParser::ParseBracedSection

The next token should be an open brace.
Parses until a matching close brace is found.
Internal brace depths are properly skipped.
=================
*/
const char *idParser::ParseBracedSection( idStr &out, int tabs ) {
	idToken token;
	int     i, depth;
	bool    doTabs = false;
	if ( tabs >= 0 ) {
		doTabs = true;
	}

	out.Empty();
	if ( !idParser::ExpectTokenString( "{" ) ) {
		return out.c_str();
	}
	out = "{";
	depth = 1;
	do {
		if ( !idParser::ReadToken( &token ) ) {
			Error( "missing closing brace" );
			return out.c_str();
		}

		// if the token is on a new line
		for ( i = 0; i < token.linesCrossed; i++ ) {
			out += "\r\n";
		}

		if ( doTabs && token.linesCrossed ) {
			i = tabs;
			if ( token[0] == '}' && i > 0 ) {
				i--;
			}
			while ( i-- > 0 ) {
				out += "\t";
			}
		}
		if ( token.type == TT_PUNCTUATION ) {
			if ( token[0] == '{' ) {
				depth++;
				if ( doTabs ) {
					tabs++;
				}
			} else if ( token[0] == '}' ) {
				depth--;
				if ( doTabs ) {
					tabs--;
				}
			}
		}

		if ( token.type == TT_STRING ) {
			out += "\"" + token + "\"";
		} else {
			out += token;
		}
		out += " ";
	} while ( depth );

	return out.c_str();
}

/*
=================
idParser::ParseRestOfLine

  parse the rest of the line
=================
*/
const char *idParser::ParseRestOfLine( idStr &out ) {
	idToken token;

	out.Empty();
	while ( idParser::ReadToken( &token ) ) {
		if ( token.linesCrossed ) {
			idParser::UnreadSourceToken( &token );
			break;
		}
		if ( out.Length() ) {
			out += " ";
		}
		out += token;
	}
	return out.c_str();
}

/*
================
idParser::UnreadToken
================
*/
void idParser::UnreadToken( idToken *token ) {
	idParser::UnreadSourceToken( token );
}

/*
================
idParser::ReadTokenOnLine
================
*/
int idParser::ReadTokenOnLine( idToken *token ) {
	idToken tok;

	if ( !idParser::ReadToken( &tok ) ) {
		return false;
	}
	// if no lines were crossed before this token
	if ( !tok.linesCrossed ) {
		*token = tok;
		return true;
	}
	//
	idParser::UnreadSourceToken( &tok );
	return false;
}

/*
================
idParser::ParseInt
================
*/
int idParser::ParseInt() {
	idToken token;

	if ( !idParser::ReadToken( &token ) ) {
		idParser::Error( "couldn't read expected integer" );
		return 0;
	}
	if ( token.type == TT_PUNCTUATION && token == "-" ) {
		idParser::ExpectTokenType( TT_NUMBER, TT_INTEGER, &token );
		// -2147483648 is fine, 2147483648 is not an int
		return (int)( 0 - token.GetUnsignedIntValue() );
	} else if ( token.type != TT_NUMBER ) {
		idParser::Error( "expected integer value, found '%s'", token.c_str() );
	}
	return token.GetIntValue();
}

/*
================
idParser::ParseBool
================
*/
bool idParser::ParseBool() {
	idToken token;

	if ( !idParser::ExpectTokenType( TT_NUMBER, 0, &token ) ) {
		idParser::Error( "couldn't read expected boolean" );
		return false;
	}
	return ( token.GetIntValue() != 0 );
}

/*
================
idParser::ParseFloat
================
*/
float idParser::ParseFloat() {
	idToken token;

	if ( !idParser::ReadToken( &token ) ) {
		idParser::Error( "couldn't read expected floating point number" );
		return 0.0f;
	}
	if ( token.type == TT_PUNCTUATION && token == "-" ) {
		idParser::ExpectTokenType( TT_NUMBER, 0, &token );
		return -token.GetFloatValue();
	} else if ( token.type != TT_NUMBER ) {
		idParser::Error( "expected float value, found '%s'", token.c_str() );
	}
	return token.GetFloatValue();
}

/*
================
idParser::Parse1DMatrix
================
*/
int idParser::Parse1DMatrix( int x, float *m ) {
	int i;

	if ( !idParser::ExpectTokenString( "(" ) ) {
		return false;
	}

	for ( i = 0; i < x; i++ ) {
		m[i] = idParser::ParseFloat();
	}

	if ( !idParser::ExpectTokenString( ")" ) ) {
		return false;
	}
	return true;
}

/*
================
idParser::Parse2DMatrix
================
*/
int idParser::Parse2DMatrix( int y, int x, float *m ) {
	int i;

	if ( !idParser::ExpectTokenString( "(" ) ) {
		return false;
	}

	for ( i = 0; i < y; i++ ) {
		if ( !idParser::Parse1DMatrix( x, m + i * x ) ) {
			return false;
		}
	}

	if ( !idParser::ExpectTokenString( ")" ) ) {
		return false;
	}
	return true;
}

/*
================
idParser::Parse3DMatrix
================
*/
int idParser::Parse3DMatrix( int z, int y, int x, float *m ) {
	int i;

	if ( !idParser::ExpectTokenString( "(" ) ) {
		return false;
	}

	for ( i = 0; i < z; i++ ) {
		if ( !idParser::Parse2DMatrix( y, x, m + i * x * y ) ) {
			return false;
		}
	}

	if ( !idParser::ExpectTokenString( ")" ) ) {
		return false;
	}
	return true;
}

/*
================
idParser::GetLastWhiteSpace
================
*/
int idParser::GetLastWhiteSpace( idStr &whiteSpace ) const {
	if ( scriptstack ) {
		scriptstack->GetLastWhiteSpace( whiteSpace );
	} else {
		whiteSpace.Clear();
	}
	return whiteSpace.Length();
}

/*
================
idParser::SetMarker
================
*/
void idParser::SetMarker() {
	marker_p = nullptr;
}

/*
================
idParser::GetStringFromMarker

The marker and the next token have to be in the same script, else there is no
text between them
================
*/
void idParser::GetStringFromMarker( idStr &out, bool clean ) {
	const char *end = scriptstack->script_p;

	if ( tokens && tokens->whiteSpaceStart_p ) {
		end = tokens->whiteSpaceStart_p;
	}
	if ( marker_p == nullptr ) {
		marker_p = scriptstack->buffer;
	}
	if ( marker_p < scriptstack->buffer || end < marker_p
		|| end > scriptstack->end_p ) {
		Warning( "the text to copy starts in another file" );
		marker_p = end = "";
	}

	idStr text;
	text.Append( marker_p, end - marker_p );

	if ( !clean ) {
		out = text;
		return;
	}

	// If cleaning then reparse
	idParser temp( text, text.Length(), "temp", flags );
	idToken  token;
	while ( temp.ReadToken( &token ) ) {
		out += token;
	}
}

/*
================
idParser::SetIncludePath
================
*/
void idParser::SetIncludePath( const char *path ) {
	idParser::includepath = path;

	// add trailing path seperator
	if ( includepath.Length() && includepath[includepath.Length() - 1] != '\\'
		&& includepath[includepath.Length() - 1] != '/' ) {
		includepath += PATHSEPERATOR_STR;
	}
}

/*
================
idParser::SetPunctuations
================
*/
void idParser::SetPunctuations( const punctuation_t *p ) {
	idParser::punctuations = p;
}

/*
================
idParser::SetFlags
================
*/
void idParser::SetFlags( int flags ) {
	idLexer *s;

	idParser::flags = flags;
	for ( s = idParser::scriptstack; s; s = s->next ) {
		s->SetFlags( flags );
	}
}

/*
================
idParser::GetFlags
================
*/
int idParser::GetFlags() const {
	return idParser::flags;
}

/*
================
idParser::SetSource
================
*/
void idParser::SetSource( idLexer *script, const char *name ) {
	script->SetFlags( idParser::flags );
	script->SetPunctuations( idParser::punctuations );
	script->next = nullptr;

	filename = name;
	scriptstack = script;
	marker_p = nullptr;
	loaded = true;

	AllocDefineHash();
}

/*
================
idParser::LoadFile
================
*/
int idParser::LoadFile( const char *filename, bool OSPath ) {
	idLexer *script;

	if ( idParser::loaded ) {
		idLib::common->FatalError(
			"idParser::loadFile: another source already loaded" );
		return false;
	}
	script = new idLexer( filename, 0, OSPath );
	if ( !script->IsLoaded() ) {
		delete script;
		return false;
	}
	idParser::OSPath = OSPath;
	SetSource( script, filename );

	return true;
}

/*
================
idParser::LoadMemory
================
*/
int idParser::LoadMemory( const char *ptr, int length, const char *name ) {
	idLexer *script;

	if ( idParser::loaded ) {
		idLib::common->FatalError(
			"idParser::loadMemory: another source already loaded" );
		return false;
	}
	script = new idLexer( ptr, length, name );
	if ( !script->IsLoaded() ) {
		delete script;
		return false;
	}
	SetSource( script, name );

	return true;
}

/*
================
idParser::FreeSource
================
*/
void idParser::FreeSource( bool keepDefines ) {
	idLexer  *script;
	define_t *define;
	indent_t *indent;
	int       i;

	// free all the scripts
	while ( scriptstack ) {
		script = scriptstack;
		scriptstack = scriptstack->next;
		delete script;
	}
	// free all the tokens
	FreeTokens( std::exchange( tokens, nullptr ) );
	// free all indents
	while ( indentstack ) {
		indent = indentstack;
		indentstack = indentstack->next;
		Mem_Free( indent );
	}
	skip = 0;
	if ( !keepDefines ) {
		// free hash table
		if ( definehash ) {
			// free defines
			for ( i = 0; i < DEFINEHASHSIZE; i++ ) {
				while ( definehash[i] ) {
					define = definehash[i];
					definehash[i] = definehash[i]->hashnext;
					FreeDefine( define );
				}
			}
			Mem_Free( idParser::definehash );
			definehash = nullptr;
		}
	}
	loaded = false;
}

/*
================
idParser::GetPunctuationFromId
================
*/
const char *idParser::GetPunctuationFromId( int id ) {
	int i;

	if ( !idParser::punctuations ) {
		idLexer lex;
		return lex.GetPunctuationFromId( id );
	}

	for ( i = 0; idParser::punctuations[i].p; i++ ) {
		if ( idParser::punctuations[i].n == id ) {
			return idParser::punctuations[i].p;
		}
	}
	return "unkown punctuation";
}

/*
================
idParser::GetPunctuationId
================
*/
int idParser::GetPunctuationId( const char *p ) {
	int i;

	if ( !idParser::punctuations ) {
		idLexer lex;
		return lex.GetPunctuationId( p );
	}

	for ( i = 0; idParser::punctuations[i].p; i++ ) {
		if ( !strcmp( idParser::punctuations[i].p, p ) ) {
			return idParser::punctuations[i].n;
		}
	}
	return 0;
}

/*
================
idParser::idParser
================
*/
idParser::idParser() = default;

/*
================
idParser::idParser
================
*/
idParser::idParser( int flags ) : flags( flags ) {}

/*
================
idParser::idParser
================
*/
idParser::idParser( const char *filename, int flags, bool OSPath )
	: flags( flags ) {
	LoadFile( filename, OSPath );
}

/*
================
idParser::idParser
================
*/
idParser::idParser( const char *ptr, int length, const char *name, int flags )
	: flags( flags ) {
	LoadMemory( ptr, length, name );
}

/*
================
idParser::~idParser
================
*/
idParser::~idParser() {
	idParser::FreeSource( false );
}
