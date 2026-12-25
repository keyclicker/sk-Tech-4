// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditFiles.h"
#include "EditSession.h"
#include "ListParms.h"
#include "Operations.h"

/*
==============================================================================

    Files as the engine sees them: those in the folders of the project and
    the game over those in the pk4 files, with paths like `maps/a.map`

==============================================================================
*/

static idJson ToJson( const editFileList_t &files ) {
	idJson list = idJson::Array();

	for ( const std::string &file : files ) {
		list.Append( file );
	}
	return list;
}

/*
================
FileList
================
*/
static editResult_t<idJson> FileList(
	idEditSession &session, const idEditParms &parms ) {
	std::string folder = parms.GetString( "folder" );
	folder.erase( folder.find_last_not_of( '/' ) + 1 );

	std::string extension = parms.GetString( "extension" );
	if ( !extension.empty() && !extension.starts_with( '.' ) ) {
		extension.insert( 0, "." );
	}

	const editFileList_t folders = EditFiles_Folders( folder );
	if ( folders.empty() && EditFiles_In( folder, "" ).empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no folder " + folder,
			.hint = "`sk4 file list` shows the folders at the top" } );
	}

	if ( parms.GetBool( "recursive" ) ) {
		return idJson::Object( {
			{ "files", ToJson( EditFiles_Tree( folder, extension.c_str() ) ) },
		} );
	}
	return idJson::Object( {
		{ "folders", ToJson( folders ) },
		{ "files", ToJson( EditFiles_In( folder, extension.c_str() ) ) },
	} );
}

/*
================
FileFind
================
*/
static editResult_t<idJson> FileFind(
	idEditSession &session, const idEditParms &parms ) {
	const std::string pattern = parms.GetString( "pattern" );
	const bool        hasFolder = pattern.contains( '/' );
	editFileList_t    files = EditFiles_Tree( "", "" );

	std::erase_if( files, [&]( std::string_view file ) {
		if ( !hasFolder ) {
			file.remove_prefix( file.rfind( '/' ) + 1 );
		}
		return !EditFiles_Matches( file, pattern );
	} );

	const size_t total = files.size();
	files.resize( CountWithin( parms, total ) );
	return idJson::Object( {
		{ "total", total },
		{ "files", ToJson( files ) },
	} );
}

/*
================
FileRead
================
*/
static editResult_t<idJson> FileRead(
	idEditSession &session, const idEditParms &parms ) {
	const std::string path = parms.GetString( "path" );

	if ( const idEditDocument *document =
			 session.Documents().FindChanged( path ) ) {
		const std::string &text = document->Text().Bytes();

		return idJson::Object( {
			{ "path", path },
			{ "source", idJson::Object( { { "type", "unsaved" } } ) },
			{ "size", text.size() },
			{ "binary", false },
			{ "text", text },
		} );
	}

	const std::unique_ptr<idFile> file = EditFiles_Open( path );

	if ( !file ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no file " + path,
			.hint = "`sk4 file find <pattern>` looks for one" } );
	}

	const editResult_t<std::string> text = EditFiles_Read( *file );
	if ( !text ) {
		return std::unexpected( text.error() );
	}

	const bool isBinary = text->contains( '\0' );
	idJson     result = idJson::Object( {
        { "path", path },
        { "source", EditFiles_Origin( *file ).ToJson() },
        { "size", text->size() },
        { "binary", isBinary },
    } );
	if ( !isBinary ) {
		result.Set( "text", *text );
	}
	return result;
}

/*
================
FileWrite

A file that is there gets its new text as one change, so its document says if
the text is damaged
================
*/
static editResult_t<idJson> FileWrite(
	idEditSession &session, const idEditParms &parms ) {
	const std::string path = parms.GetString( "path" );
	const std::string text = parms.GetString( "text" );
	idEditDocuments  &documents = session.Documents();

	const auto document = documents.Open( path );
	if ( document ) {
		const std::string before = ( *document )->Text().Bytes();

		return ( *document )->Change( { { 0, before, text } } ).transform( [] {
			return idJson::Object();
		} );
	}
	if ( document.error().code != EDIT_NOT_FOUND ) {
		return std::unexpected( document.error() );
	}
	return documents.Create( path, text ).transform( []( auto * ) {
		return idJson::Object();
	} );
}

/*
================
File_AddOperations
================
*/
void File_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "file.list",
		.help = "List a folder of the game and the project, pk4 files "
				"included.",
		.parms = {
			{ .name = "folder",
				.help = "like `maps/game`, empty for the top",
				.defaultValue = "",
				.positional = true },
			{ .name = "extension",
				.help = "only files with this extension",
				.defaultValue = "" },
			{ .name = "recursive",
				.help = "all files in the folders below, too",
				.type = EDIT_BOOL,
				.defaultValue = false },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = FileList,
	} );

	table.Add( {
		.name = "file.find",
		.help = "Find files of the game and the project by name.",
		.parms = {
			{ .name = "pattern",
				.help = "`*` is any text, `?` any character. With a / in it, "
						"it is about the whole path, otherwise about the name",
				.required = true,
				.positional = true },
			LimitParm(),
		},
		.needs = EDIT_NEEDS_FILES,
		.function = FileFind,
		.text = "files",
	} );

	table.Add( {
		.name = "file.read",
		.help = "Read a file as the engine sees it, and tell whether it is in "
				"a pk4 or loose.",
		.parms = {
			{ .name = "path",
				.help = "like `maps/game/a.map`",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = FileRead,
		.text = "text",
	} );

	table.Add( {
		.name = "file.write",
		.help = "Write a text file of the project. One of the game is not "
				"touched, the project gets a file that takes its place.",
		.parms = {
			{ .name = "path",
				.help = "like `script/my_mod.script`",
				.required = true,
				.positional = true },
			{ .name = "text",
				.help = "all of the file, in characters of Latin-1",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = FileWrite,
	} );
}
