// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditDeclCheck.h"
#include "EditSession.h"
#include "Operations.h"

/*
==============================================================================

    Parameters and places that several operations have

==============================================================================
*/

static std::vector<const char *> TypeNames() {
	std::vector<const char *> names;

	for ( const editDeclType_t &type : EditDecl_Types() ) {
		names.push_back( type.name );
	}
	return names;
}

static editParm_t TypeParm( bool required ) {
	return { .name = "type",
		.help = "`sk4 decl types` tells what they are",
		.type = EDIT_ENUM,
		.required = required,
		.positional = required,
		.values = TypeNames() };
}

static declType_t GetType( const idEditParms &parms ) {
	return EditDecl_TypeFromName( parms.GetString( "type" ) );
}

/*
================
FindDecl
================
*/
static editResult_t<editDeclPlace_t> FindDecl(
	const idEditDecls &decls, declType_t type, const std::string &name ) {
	if ( const editDeclPlace_t *found = decls.Find( type, name ) ) {
		return *found;
	}
	return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
		.message = "there is no " + std::string( EditDecl_TypeName( type ) )
			+ " \"" + name + "\"",
		.hint = "`sk4 decl list --type "
			+ std::string( EditDecl_TypeName( type ) )
			+ " <pattern>` looks for one" } );
}

static idJson ToJson( const editDeclPlace_t &place ) {
	return idJson::Object( {
		{ "type", EditDecl_TypeName( place.decl->type ) },
		{ "name", place.decl->name },
		{ "file", place.source->path },
		{ "line", place.decl->line },
	} );
}

static idJson ToJson( const std::vector<std::string> &names ) {
	idJson list = idJson::Array();

	for ( const std::string &name : names ) {
		list.Append( name );
	}
	return list;
}

static idJson OriginOf( const editDeclSource_t &source ) {
	if ( source.isUnsaved ) {
		return idJson::Object( { { "type", "unsaved" } } );
	}
	return source.origin.ToJson();
}

/*
================
DeclTypes
================
*/
static editResult_t<idJson> DeclTypes(
	idEditSession &session, const idEditParms &parms ) {
	idJson types = idJson::Array();

	for ( const editDeclType_t &type : EditDecl_Types() ) {
		idJson entry = idJson::Object( {
			{ "type", type.name },
			{ "help", type.help },
		} );

		const auto folder = std::ranges::find(
			EditDecl_Folders(), type.type, &editDeclFolder_t::type );
		if ( folder != EditDecl_Folders().end() ) {
			entry.Set( "folder", folder->folder );
			entry.Set( "extension", folder->extension );
		}
		types.Append( std::move( entry ) );
	}
	return idJson::Object( { { "types", std::move( types ) } } );
}

/*
================
DeclList
================
*/
static editResult_t<idJson> DeclList(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	const std::string pattern = parms.GetString( "pattern" );
	const std::string from = parms.GetString( "from" );
	const bool        hasType = parms.Has( "type" );
	const declType_t  type = hasType ? GetType( parms ) : DECL_MAX_TYPES;

	// asked once for a file and not for each of its decls
	const editDeclSource_t *source = nullptr;
	bool                    isWanted = false;

	idJson list = idJson::Array();
	for ( const editDeclPlace_t &place : ( *decls )->Decls() ) {
		if ( place.source != source ) {
			source = place.source;
			isWanted = from == "all"
				|| ( source->isUnsaved
					   || session.IsInProject( source->origin ) )
					== ( from == "project" );
		}
		if ( isWanted && ( !hasType || place.decl->type == type )
			&& EditFiles_Matches( place.decl->name, pattern ) ) {
			list.Append( ToJson( place ) );
		}
	}
	return idJson::Object( { { "decls", std::move( list ) } } );
}

/*
================
DeclShow
================
*/
static editResult_t<idJson> DeclShow(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	const auto place =
		FindDecl( **decls, GetType( parms ), parms.GetString( "name" ) );
	if ( !place ) {
		return std::unexpected( place.error() );
	}

	idJson result = ToJson( *place );
	result.Set( "source", OriginOf( *place->source ) );
	result.Set( "text", place->Text() );

	if ( place->decl->type != DECL_ENTITYDEF
		&& place->decl->type != DECL_MAPDEF ) {
		return result;
	}

	const editInheritance_t inheritance = ( *decls )->Inherit( *place );
	idJson                  keys = idJson::Array();

	for ( const editInheritedKey_t &key : inheritance.keys ) {
		keys.Append( idJson::Object( {
			{ "key", key.key },
			{ "value", key.value },
			{ "from", key.from },
		} ) );
	}
	result.Set( "ancestors", ToJson( inheritance.ancestors ) );
	if ( !inheritance.missing.empty() ) {
		result.Set( "missing", ToJson( inheritance.missing ) );
	}
	result.Set( "keys", std::move( keys ) );
	return result;
}

/*
================
DeclCheck

That a decl is damaged is a result and not an error: this operation has worked
================
*/
static editResult_t<idJson> DeclCheck(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	idEditDeclCheck check( session, **decls );

	if ( parms.Has( "name" ) != parms.Has( "type" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a decl is named by its `type` and its `name`" );
	}
	if ( parms.Has( "name" ) ) {
		const auto place =
			FindDecl( **decls, GetType( parms ), parms.GetString( "name" ) );
		if ( !place ) {
			return std::unexpected( place.error() );
		}
		check.Check( *place );
	} else if ( parms.Has( "file" ) ) {
		const std::string path = parms.GetString( "file" );
		const auto        source = std::ranges::find_if(
            ( *decls )->Sources(), [&]( const editDeclSource_t &source ) {
                return idStr::IcmpPath( source.path.c_str(), path.c_str() )
                    == 0;
            } );

		if ( source == ( *decls )->Sources().end() ) {
			return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
				.message = "the engine reads no decls from " + path,
				.hint = "`sk4 decl types` shows the folders" } );
		}
		check.CheckFile( *source );
	} else {
		for ( const editDeclSource_t &source : ( *decls )->Sources() ) {
			if ( source.isUnsaved || session.IsInProject( source.origin ) ) {
				check.CheckFile( source );
			}
		}
	}

	const editDeclCheck_t result = check.Take();
	idJson                problems = idJson::Array();

	for ( const editWarning_t &problem : result.problems ) {
		problems.Append( EditWarning_ToJson( problem ) );
	}
	return idJson::Object( {
		{ "valid", result.problems.empty() && result.damaged.empty() },
		{ "problems", std::move( problems ) },
		{ "damaged", ToJson( result.damaged ) },
		{ "notParsed", ToJson( result.notParsed ) },
	} );
}

/*
================
Decl_AddOperations
================
*/
void Decl_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "decl.types",
		.help = "The types of decls, and the folder and extension of files "
				"that have them.",
		.function = DeclTypes,
		.text = "types",
	} );

	table.Add( {
		.name = "decl.list",
		.help = "List decls of the game and the project.",
		.parms = {
			{ .name = "pattern",
				.help = "for the whole name, `*` is any text and `?` any "
						"character",
				.defaultValue = "*",
				.positional = true },
			TypeParm( false ),
			{ .name = "from",
				.help = "files of the project, files of the game, or both",
				.type = EDIT_ENUM,
				.defaultValue = "all",
				.values = { "all", "project", "game" } },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = DeclList,
		.text = "decls",
	} );

	table.Add( {
		.name = "decl.show",
		.help = "The text of a decl, and where it is. For an entityDef also "
				"its keys, each with the entityDef that it comes from.",
		.parms = {
			TypeParm( true ),
			{ .name = "name",
				.help = "like `textures/base_wall/lfwall13f3`",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = DeclShow,
		.text = "text",
	} );

	table.Add( {
		.name = "decl.check",
		.help = "Parse decls as the engine does and tell what it doesn't "
				"like: one, those of a file, or all of the project. Of a "
				"`model` only the braces are checked.",
		.parms = {
			TypeParm( false ),
			{ .name = "name", .help = "of one decl, with its `type`" },
			{ .name = "file", .help = "like `materials/my_mod.mtr`" },
		},
		.needs = EDIT_NEEDS_DECLS,
		.function = DeclCheck,
		.text = "problems",
	} );
}
