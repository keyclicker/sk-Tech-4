// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditFiles.h"

struct fileListDeleter_t {
	void operator()( idFileList *list ) const {
		fileSystem->FreeFileList( list );
	}
};

/*
================
ListNames

What the engine finds in a folder, with the folder in front. The extension
"/" is for folders, an empty one for everything
================
*/
static editFileList_t ListNames(
	const std::string &folder, const char *extension ) {
	const std::unique_ptr<idFileList, fileListDeleter_t> list(
		fileSystem->ListFiles( folder.c_str(), extension, true ) );
	const std::string prefix = folder.empty() ? "" : folder + "/";
	editFileList_t    names;

	for ( const idStr &name : list->GetList() ) {
		names.push_back( prefix + name.c_str() );
	}
	return names;
}

editFileList_t EditFiles_Folders( const std::string &folder ) {
	return ListNames( folder, "/" );
}

/*
================
EditFiles_In

A pk4 may have entries for its folders, and the engine takes them for files
================
*/
editFileList_t EditFiles_In(
	const std::string &folder, const char *extension ) {
	const editFileList_t folders = EditFiles_Folders( folder );
	editFileList_t       files = ListNames( folder, extension );

	std::erase_if( files, [&]( const std::string &file ) {
		return std::ranges::contains( folders, file );
	} );
	return files;
}

/*
================
EditFiles_Tree

All files in a folder and those below. The engine's ListFilesTree finds
nothing in a pk4 when it starts at the top
================
*/
editFileList_t EditFiles_Tree(
	const std::string &folder, const char *extension ) {
	editFileList_t files = EditFiles_In( folder, extension );

	for ( const std::string &name : EditFiles_Folders( folder ) ) {
		files.append_range( EditFiles_Tree( name, extension ) );
	}
	return files;
}

/*
================
EditFiles_Matches

All of the name has to match. idStr::Filter is for completing names and
leaves the end open
================
*/
bool EditFiles_Matches( std::string_view name, std::string_view pattern ) {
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
EditFiles_Origin
================
*/
editOrigin_t EditFiles_Origin( idFile &file ) {
	editOrigin_t origin = {
		.isPacked = dynamic_cast<idFile_InZip *>( &file ) != nullptr,
		.path = file.GetFullPath(),
	};

	// the path in a pk4 begins with that of the pk4
	if ( origin.isPacked ) {
		origin.path.resize( origin.path.size() - strlen( file.GetName() ) - 1 );
	}
	return origin;
}

idJson editOrigin_t::ToJson() const {
	return idJson::Object( {
		{ "type", isPacked ? "pk4" : "loose" },
		{ "path", idJson::FromUTF8( path ) },
	} );
}

/*
================
EditFiles_Open
================
*/
std::unique_ptr<idFile> EditFiles_Open( const std::string &path ) {
	return std::unique_ptr<idFile>( fileSystem->OpenFileRead( path.c_str() ) );
}

/*
================
EditFiles_Read
================
*/
editResult_t<std::string> EditFiles_Read( idFile &file ) {
	std::string bytes( file.Length(), '\0' );

	if ( file.Read( bytes.data(), bytes.size() ) != (int)bytes.size() ) {
		return EditFail( EDIT_INVALID_FILE, "the file can't be read to its end",
			file.GetName() );
	}
	return bytes;
}

/*
================
EditFiles_Written

The system knows the time better than the engine, which counts seconds. How
wide its number is differs between systems
================
*/
std::string EditFiles_Written( const std::filesystem::path &path ) {
	std::error_code error;
	const auto      time = std::filesystem::last_write_time( path, error );
	const auto      nanoseconds =
		std::chrono::duration_cast<std::chrono::nanoseconds>(
			time.time_since_epoch() );

	return std::to_string( static_cast<int64_t>( nanoseconds.count() ) );
}

/*
================
EditFiles_State
================
*/
std::string EditFiles_State( const std::string &path ) {
	const std::unique_ptr<idFile> file = EditFiles_Open( path );
	if ( !file ) {
		return {};
	}

	const std::string origin = EditFiles_Origin( *file ).path;
	return origin + " " + EditFiles_Written( origin ) + " "
		+ std::to_string( file->Length() );
}
