// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditAssets.h"
#include "EditDeclCheck.h"
#include "EditSession.h"
#include "ListParms.h"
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

static editParm_t NameParm() {
	return { .name = "name",
		.help = "like `textures/base_wall/lfwall13f3`",
		.required = true,
		.positional = true };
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
		const editDeclFolder_t &folder = EditDecl_FolderForType( type.type );

		types.Append( idJson::Object( {
			{ "type", type.name },
			{ "help", type.help },
			{ "folder", folder.folder },
			{ "extension", folder.extension },
		} ) );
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

	std::vector<const editDeclPlace_t *> found;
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
			found.push_back( &place );
		}
	}

	idJson list = idJson::Array();
	for ( size_t i = 0; i < CountWithin( parms, found.size() ); i++ ) {
		list.Append( ToJson( *found[i] ) );
	}
	return idJson::Object( {
		{ "total", found.size() },
		{ "decls", std::move( list ) },
	} );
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

That a decl is damaged is a result and not an error: this operation has worked.
What is missing doesn't make one invalid, as shipped ones miss things, too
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
	const idEditAssets    assets( session.Documents(), **decls );
	idJson                missing = idJson::Array();

	for ( const editDeclPlace_t &place : result.checked ) {
		for ( const editReference_t &reference : assets.MissingOf(
				  EditAssets_InDecl( *place.source->file, *place.decl ) ) ) {
			// the brushes of an entity are a model by its name
			if ( place.decl->type == DECL_SKIN
				&& reference.asset.type == "model" ) {
				continue;
			}
			missing.Append( idJson::Object( {
				{ "type", reference.asset.type },
				{ "name", reference.asset.name },
				{ "usedBy", place.decl->name },
			} ) );
		}
	}

	idJson problems = idJson::Array();

	for ( const editWarning_t &problem : result.problems ) {
		problems.Append( EditWarning_ToJson( problem ) );
	}
	return idJson::Object( {
		{ "valid", result.problems.empty() && result.damaged.empty() },
		{ "problems", std::move( problems ) },
		{ "damaged", ToJson( result.damaged ) },
		{ "notParsed", ToJson( result.notParsed ) },
		{ "missing", std::move( missing ) },
	} );
}

/*
==============================================================================

    Changes

==============================================================================
*/

// the document that has a decl, and the decl in it
struct openDecl_t {
	idEditDeclFile   *file;
	const editDecl_t *decl;
};

static editResult_t<openDecl_t> OpenDecl(
	idEditSession &session, const idEditParms &parms ) {
	const declType_t type = GetType( parms );

	return session.Decls()
		.and_then( [&]( const idEditDecls *decls ) {
			return FindDecl( *decls, type, parms.GetString( "name" ) );
		} )
		.and_then( [&]( const editDeclPlace_t &place ) {
			const std::string name = place.decl->name;

			return session.Documents()
				.OpenAs<idEditDeclFile>( place.source->path )
				.transform( [&]( idEditDeclFile *file ) {
					return openDecl_t{ file, file->Find( type, name ) };
				} );
		} );
}

// the decl of a name as it is after a change
static editResult_t<idJson> DeclNow(
	idEditSession &session, declType_t type, const std::string &name ) {
	return session.Decls().and_then( [&]( const idEditDecls *decls ) {
		return FindDecl( *decls, type, name )
			.transform( []( const editDeclPlace_t &place ) {
				return ToJson( place );
			} );
	} );
}

static editResult_t<void> CheckNewName(
	const idEditDecls &decls, declType_t type, const std::string &name ) {
	if ( !EditDecl_IsPlainName( name ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"\"" + name
				+ "\" is no name for a decl: it begins with a letter, and has "
				  "letters, digits and _ / . in it" );
	}
	if ( const editDeclPlace_t *known = decls.Find( type, name ) ) {
		return std::unexpected( editError_t{ .code = EDIT_ALREADY_EXISTS,
			.message = "there is " + std::string( EditDecl_TypeName( type ) )
				+ " \"" + known->decl->name + "\" already",
			.file = known->source->path,
			.line = known->decl->line } );
	}
	return {};
}

/*
================
DeclCreate
================
*/
static editResult_t<idJson> DeclCreate(
	idEditSession &session, const idEditParms &parms ) {
	const declType_t        type = GetType( parms );
	const editDeclFolder_t &folder = EditDecl_FolderForType( type );
	const std::string       name = parms.GetString( "name" );

	const editResult_t<void> checked =
		session.Decls().and_then( [&]( const idEditDecls *decls ) {
			return CheckNewName( *decls, type, name );
		} );
	if ( !checked ) {
		return std::unexpected( checked.error() );
	}

	// one file for all that has no better place
	std::string path = parms.GetString( "file" );
	if ( path.empty() ) {
		const auto project = session.GetProject();
		if ( !project ) {
			return std::unexpected( project.error() );
		}
		path = std::string( folder.folder ) + "/" + ( *project )->content
			+ folder.extension;
	}
	if ( !EditDecl_FolderForPath( path ) ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = "the engine reads no decls from " + path,
			.hint = "`sk4 decl types` shows the folders" } );
	}

	idEditDocuments &documents = session.Documents();
	auto             file = documents.OpenAs<idEditDeclFile>( path );
	if ( !file && file.error().code == EDIT_NOT_FOUND ) {
		file = documents.Create( path, "" ).and_then( [&]( idEditDocument * ) {
			return documents.OpenAs<idEditDeclFile>( path );
		} );
	}

	return file
		.and_then( [&]( idEditDeclFile *opened ) {
			return opened->Add( type, name, parms.GetString( "text" ) );
		} )
		.and_then( [&] { return DeclNow( session, type, name ); } );
}

/*
================
ChangeDecl

Do something to a decl, and answer with where it is then
================
*/
template<class function_t>
static editResult_t<idJson> ChangeDecl( idEditSession &session,
	const idEditParms &parms, const function_t &function ) {
	return OpenDecl( session, parms )
		.and_then( [&]( const openDecl_t &open ) { return function( open ); } )
		.and_then( [&] {
			return DeclNow(
				session, GetType( parms ), parms.GetString( "name" ) );
		} );
}

static editResult_t<void> CheckHasKeys( const idEditParms &parms ) {
	const declType_t type = GetType( parms );

	if ( type != DECL_ENTITYDEF && type != DECL_MAPDEF ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"only an entityDef and a mapDef have keys, the others take a new "
			"`text`" );
	}
	return {};
}

// A change moves what is behind it, so the decl is looked up for each key
static editResult_t<void> SetKeys(
	const openDecl_t &open, const editKeys_t &keys ) {
	const declType_t  type = open.decl->type;
	const std::string name = open.decl->name;

	for ( const auto &[key, value] : keys ) {
		const editResult_t<void> changed =
			open.file->SetKey( *open.file->Find( type, name ), key, value );
		if ( !changed ) {
			return changed;
		}
	}
	return {};
}

static editResult_t<void> RemoveKeys(
	const openDecl_t &open, const std::vector<std::string> &keys ) {
	const declType_t  type = open.decl->type;
	const std::string name = open.decl->name;

	for ( const std::string &key : keys ) {
		const editResult_t<void> changed =
			open.file->RemoveKey( *open.file->Find( type, name ), key );
		if ( !changed ) {
			return changed;
		}
	}
	return {};
}

/*
================
DeclSet
================
*/
static editResult_t<idJson> DeclSet(
	idEditSession &session, const idEditParms &parms ) {
	if ( parms.Has( "keys" ) == parms.Has( "text" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"it takes either `keys` with values or a new `text`" );
	}
	if ( parms.Has( "text" ) ) {
		return ChangeDecl( session, parms, [&]( const openDecl_t &open ) {
			return open.file->Replace( *open.decl, parms.GetString( "text" ) );
		} );
	}

	return CheckHasKeys( parms ).and_then( [&] {
		return ChangeDecl( session, parms, [&]( const openDecl_t &open ) {
			return SetKeys( open, parms.GetKeys( "keys" ) );
		} );
	} );
}

static editResult_t<idJson> DeclUnset(
	idEditSession &session, const idEditParms &parms ) {
	return CheckHasKeys( parms ).and_then( [&] {
		return ChangeDecl( session, parms, [&]( const openDecl_t &open ) {
			return RemoveKeys( open, parms.GetStrings( "keys" ) );
		} );
	} );
}

/*
================
WarnOfHidden

There may be another decl with the name in a later file, which counts now
================
*/
static editResult_t<void> WarnOfHidden(
	idEditSession &session, const editAsset_t &asset ) {
	return session.Decls().transform( [&]( const idEditDecls *decls ) {
		if ( const editDeclPlace_t *hidden = decls->FindCanonical(
				 EditDecl_TypeFromName( asset.type ), asset.name ) ) {
			session.AddWarning( "file " + hidden->source->path + ", line "
				+ std::to_string( hidden->decl->line ) + ": there is another \""
				+ asset.name + "\", which counts from now on" );
		}
	} );
}

/*
================
DeclDelete
================
*/
static editResult_t<idJson> DeclDelete(
	idEditSession &session, const idEditParms &parms ) {
	const auto open = OpenDecl( session, parms );
	if ( !open ) {
		return std::unexpected( open.error() );
	}

	const editAsset_t asset = { EditDecl_TypeName( open->decl->type ),
		open->decl->name };
	if ( const auto removed = open->file->Remove( *open->decl ); !removed ) {
		return std::unexpected( removed.error() );
	}
	if ( const auto warned = WarnOfHidden( session, asset ); !warned ) {
		return std::unexpected( warned.error() );
	}

	const auto decls = session.Decls();
	return idEditAssets( session.Documents(), **decls )
		.UsersOf( asset )
		.transform( [&]( const std::vector<editUser_t> &users ) {
			idJson result = idJson::Object( {
				{ "type", asset.type },
				{ "name", asset.name },
			} );
			EditAssets_SetUsers( result, users );
			return result;
		} );
}

/*
================
RenameIn

Change the references in one file, and take them out of the user: what is left
nobody could change
================
*/
static editResult_t<int> RenameIn( idEditSession &session, editUser_t &user,
	const editAsset_t &asset, const std::string &newName, editHunks_t hunks ) {
	const size_t numOthers = hunks.size();
	bool         hasMaterial = false;

	std::erase_if(
		user.references.list, [&]( const editReference_t &reference ) {
			if ( reference.asset != asset || !reference.range.Length() ) {
				return false;
			}
			hunks.push_back( { reference.range.begin,
				std::string( reference.range.In( user.text ) ), newName } );
			hasMaterial |= reference.asset.type == "material";
			return true;
		} );
	if ( hunks.empty() ) {
		return 0;
	}
	std::ranges::sort( hunks, {}, &editHunk_t::offset );

	if ( hasMaterial && user.path.ends_with( ".map" ) ) {
		session.AddWarning( "file " + user.path
			+ ", line 1: the map has to be compiled again, the materials of "
			  "its walls are in the .proc and the .cm" );
	}

	const int count = static_cast<int>( hunks.size() - numOthers );
	return session.Documents()
		.Open( user.path )
		.and_then( [&]( idEditDocument *document ) {
			return document->Change( std::move( hunks ) );
		} )
		.transform( [&] { return count; } );
}

/*
================
DeclRename
================
*/
static editResult_t<idJson> DeclRename(
	idEditSession &session, const idEditParms &parms ) {
	const declType_t  type = GetType( parms );
	const std::string given = parms.GetString( "newName" );

	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}
	const auto place = FindDecl( **decls, type, parms.GetString( "name" ) );
	if ( !place ) {
		return std::unexpected( place.error() );
	}
	if ( const auto checked = CheckNewName( **decls, type, given ); !checked ) {
		return std::unexpected( checked.error() );
	}

	// each reference keeps its extension, if it has one
	const std::string newName = given.substr( 0, given.rfind( '.' ) );
	const editAsset_t asset = { EditDecl_TypeName( type ), place->decl->name };

	auto users = idEditAssets( session.Documents(), **decls ).UsersOf( asset );
	if ( !users ) {
		return std::unexpected( users.error() );
	}

	// the decl itself, in a file that may have references, too
	const std::string &text = place->source->file->Text().Bytes();
	mapRange_t         range = place->decl->nameRange;
	if ( text[range.begin] == '"' ) {
		range = { range.begin + 1, range.end - 1 };
	}
	const std::string_view oldName = range.In( text );
	const editHunk_t       ownHunk = { range.begin,
			  std::string( oldName.substr( 0, oldName.rfind( '.' ) ) ), newName };
	const std::string      ownPath = place->source->path;

	if ( !std::ranges::contains( *users, ownPath, &editUser_t::path ) ) {
		users->push_back( { ownPath, text, {} } );
	}

	int count = 0;
	for ( editUser_t &user : *users ) {
		const auto renamed = RenameIn( session, user, asset, newName,
			user.path == ownPath ? editHunks_t{ ownHunk } : editHunks_t() );
		if ( !renamed ) {
			return std::unexpected( renamed.error() );
		}
		count += *renamed;
	}
	if ( const auto warned = WarnOfHidden( session, asset ); !warned ) {
		return std::unexpected( warned.error() );
	}

	return DeclNow( session, type, given ).transform( [&]( idJson result ) {
		result.Set( "references", count );
		EditAssets_SetUsers( result, *users );
		return result;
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
			LimitParm(),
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
			NameParm(),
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

	table.Add( {
		.name = "decl.create",
		.help = "Add a decl to a file of the project.",
		.parms = {
			TypeParm( true ),
			NameParm(),
			{ .name = "text",
				.help = "the braces and what is in them, or all of the decl",
				.required = true,
				.positional = true },
			{ .name = "file",
				.help = "like `materials/my_mod.mtr`, which is what it is "
						"without it. A new file is made",
				.defaultValue = "" },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = DeclCreate,
	} );

	table.Add( {
		.name = "decl.set",
		.help = "Set keys of an entityDef, new ones or those it has, or "
				"change the text of any decl.",
		.parms = {
			TypeParm( true ),
			NameParm(),
			{ .name = "keys",
				.help = "keys of an entityDef or a mapDef and their values, "
						"like `mass=50 \"size=8 8 8\"`",
				.type = EDIT_KEYS,
				.positional = true },
			{ .name = "text",
				.help = "the braces and what is in them, or all of the decl "
						"as `decl.show` has it" },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = DeclSet,
	} );

	table.Add( {
		.name = "decl.unset",
		.help = "Remove keys of an entityDef, so that those it inherits "
				"count.",
		.parms = {
			TypeParm( true ),
			NameParm(),
			{ .name = "keys",
				.help = "the names of the keys",
				.type = EDIT_LIST,
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = DeclUnset,
	} );

	table.Add( {
		.name = "decl.rename",
		.help = "Rename a decl and what refers to it. Names that may refer to "
				"it stay and are in `maybe`, `usedBy` has what can't be "
				"changed, like models.",
		.parms = {
			TypeParm( true ),
			NameParm(),
			{ .name = "newName",
				.help = "there must be no decl with it",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = DeclRename,
	} );

	table.Add( {
		.name = "decl.delete",
		.help = "Delete a decl, and tell what still refers to it.",
		.parms = { TypeParm( true ), NameParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = DeclDelete,
	} );
}
