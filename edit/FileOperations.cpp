// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditSession.h"
#include "Operations.h"

/*
==============================================================================

    Files as the engine sees them: those in the folders of the project and
    the game over those in the pk4 files, with paths like `maps/a.map`

==============================================================================
*/

struct fileListDeleter_t {
	void operator()( idFileList *list ) const {
		fileSystem->FreeFileList( list );
	}
};

using fileList_t = std::vector<std::string>;

/*
================
ListNames

What the engine finds in a folder, with the folder in front. The extension
"/" is for folders, an empty one for everything
================
*/
static fileList_t ListNames(
	const std::string &folder, const char *extension ) {
	const std::unique_ptr<idFileList, fileListDeleter_t> list(
		fileSystem->ListFiles( folder.c_str(), extension, true ) );
	const std::string prefix = folder.empty() ? "" : folder + "/";
	fileList_t        names;

	for ( const idStr &name : list->GetList() ) {
		names.push_back( prefix + name.c_str() );
	}
	return names;
}

static fileList_t ListFolders( const std::string &folder ) {
	return ListNames( folder, "/" );
}

/*
================
ListFiles

A pk4 may have entries for its folders, and the engine takes them for files
================
*/
static fileList_t ListFiles(
	const std::string &folder, const char *extension ) {
	const fileList_t folders = ListFolders( folder );
	fileList_t       files = ListNames( folder, extension );

	std::erase_if( files, [&]( const std::string &file ) {
		return std::ranges::contains( folders, file );
	} );
	return files;
}

/*
================
ListTree

All files in a folder and those below. The engine's ListFilesTree finds
nothing in a pk4 when it starts at the top
================
*/
static fileList_t ListTree( const std::string &folder, const char *extension ) {
	fileList_t files = ListFiles( folder, extension );

	for ( const std::string &name : ListFolders( folder ) ) {
		files.append_range( ListTree( name, extension ) );
	}
	return files;
}

static idJson ToJson( const fileList_t &files ) {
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

	const fileList_t folders = ListFolders( folder );
	if ( folders.empty() && ListFiles( folder, "" ).empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no folder " + folder,
			.hint = "`sk4 file list` shows the folders at the top" } );
	}

	if ( parms.GetBool( "recursive" ) ) {
		return idJson::Object( {
			{ "files", ToJson( ListTree( folder, extension.c_str() ) ) },
		} );
	}
	return idJson::Object( {
		{ "folders", ToJson( folders ) },
		{ "files", ToJson( ListFiles( folder, extension.c_str() ) ) },
	} );
}

/*
================
MatchesPattern

All of the name has to match. idStr::Filter is for completing names and
leaves the end open
================
*/
static bool MatchesPattern( std::string_view name, std::string_view pattern ) {
	size_t in = 0;
	size_t at = 0;
	size_t star = std::string_view::npos;
	size_t restart = 0;

	while ( in < name.size() ) {
		if ( at < pattern.size() && pattern[at] == '*' ) {
			star = at++;
			restart = in;
		} else if ( at < pattern.size()
			&& ( pattern[at] == '?'
				|| idStr::ToLower( pattern[at] )
					== idStr::ToLower( name[in] ) ) ) {
			at++;
			in++;
		} else if ( star != std::string_view::npos ) {
			// the last star takes one more character
			at = star + 1;
			in = ++restart;
		} else {
			return false;
		}
	}
	return pattern.find_first_not_of( '*', at ) == std::string_view::npos;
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
	fileList_t        files = ListTree( "", "" );

	std::erase_if( files, [&]( std::string_view file ) {
		if ( !hasFolder ) {
			file.remove_prefix( file.rfind( '/' ) + 1 );
		}
		return !MatchesPattern( file, pattern );
	} );
	return idJson::Object( { { "files", ToJson( files ) } } );
}

/*
================
FileSource

Where a file comes from: a pk4, or a file of its own
================
*/
static idJson FileSource( idFile &file ) {
	std::string path = file.GetFullPath();
	const bool  isPacked = dynamic_cast<idFile_InZip *>( &file ) != nullptr;

	// the path in a pk4 begins with that of the pk4
	if ( isPacked ) {
		path.resize( path.size() - strlen( file.GetName() ) - 1 );
	}
	return idJson::Object( {
		{ "type", isPacked ? "pk4" : "loose" },
		{ "path", idJson::FromUTF8( path ) },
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

	const std::unique_ptr<idFile> file(
		fileSystem->OpenFileRead( path.c_str() ) );

	if ( !file ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no file " + path,
			.hint = "`sk4 file find <pattern>` looks for one" } );
	}

	std::string text( file->Length(), '\0' );
	if ( file->Read( text.data(), text.size() ) != (int)text.size() ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_FILE,
			.message = "the file can't be read to its end",
			.file = path } );
	}

	const bool isBinary = text.contains( '\0' );
	idJson     result = idJson::Object( {
        { "path", path },
        { "source", FileSource( *file ) },
        { "size", text.size() },
        { "binary", isBinary },
    } );
	if ( !isBinary ) {
		result.Set( "text", text );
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
