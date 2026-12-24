// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditProject.h"

namespace fs = std::filesystem;

const std::vector<const char *> editGames = { BASE_GAMEDIR, "d3xp" };

/*
================
ContentName

The engine finds folders by their name in lower case only
================
*/
static std::string ContentName( std::string_view name ) {
	std::string content;

	for ( const char c : name ) {
		const char lower = idStr::ToLower( c );
		const bool isPlain = ( lower >= 'a' && lower <= 'z' )
			|| ( lower >= '0' && lower <= '9' ) || lower == '-';
		content += isPlain ? lower : '_';
	}
	return content;
}

/*
================
idEditProject::CheckContent
================
*/
std::expected<void, editError_t> idEditProject::CheckContent() const {
	const bool isGame =
		std::ranges::contains( editGames, content ) || content == DEMO_GAMEDIR;

	if ( content.empty() || content != ContentName( content ) || isGame ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = "\"" + content + "\" can't be a folder for content",
			.hint = "it has letters in lower case, digits, - and _, and is "
					"not the name of a game" } );
	}
	return {};
}

/*
================
idEditProject::Open
================
*/
std::expected<idEditProject, editError_t> idEditProject::Open(
	const fs::path &folder ) {
	const fs::path path = folder / FILE_NAME;
	std::ifstream  file( path, std::ios::binary );

	if ( !file ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_PROJECT,
			.message = "there is no " + path.string(),
			.hint = "`sk4 project create <folder>` makes a project" } );
	}

	std::ostringstream text;
	text << file.rdbuf();

	const auto invalid = [&]( std::string message, int line = 0 ) {
		return std::unexpected( editError_t{
			EDIT_INVALID_FILE, std::move( message ), path.string(), line } );
	};

	const auto json = idJson::Parse( text.str() );
	if ( !json ) {
		return invalid( json.error().message, json.error().line );
	}
	if ( !json->IsObject() ) {
		return invalid( "a project is an object" );
	}

	idEditProject project;
	project.folder = folder;

	const struct {
		const char  *name;
		std::string &value;
		bool         required;
	} members[] = {
		{ "name", project.name, true },
		{ "game", project.game, false },
		{ "content", project.content, true },
		{ "startMap", project.startMap, false },
	};

	for ( const auto &member : members ) {
		const idJson *value = json->Find( member.name );

		if ( !value && !member.required ) {
			continue;
		}
		if ( !value || !value->IsString() || !value->GetText() ) {
			return invalid(
				std::string( "\"" ) + member.name + "\" has to be a string" );
		}
		member.value = *value->GetText();
	}

	if ( !std::ranges::contains( editGames, project.game ) ) {
		return invalid( "there is no game \"" + project.game + "\"" );
	}
	if ( const auto checked = project.CheckContent(); !checked ) {
		return invalid( checked.error().message );
	}
	return project;
}

/*
================
FileChange

A file in the folder of a project that gets a text at its end, or starts with
it
================
*/
static editFileChange_t FileChange( const fs::path &folder, const char *name,
	const std::string &before, const std::string &added ) {
	const fs::path file = folder / name;
	const bool     isNew = !fs::exists( file );

	return { .path = name,
		.file = file,
		.isNew = isNew,
		.diff = EditDiff_Unified( { isNew ? "" : name, name }, before + added,
			{ { before.size(), "", added } } ) };
}

/*
================
idEditProject::IgnoreLocalFolder

Tell Git about LOCAL_FOLDER, and keep what somebody else has told it. Gives
the text to add, empty if Git knows
================
*/
editFileChange_t idEditProject::IgnoreLocalFolder( std::string &text ) const {
	const char       *name = ".gitignore";
	const std::string wanted = std::string( LOCAL_FOLDER ) + "/";

	std::ifstream     file( folder / name, std::ios::binary );
	const std::string before( std::istreambuf_iterator<char>( file ), {} );

	std::istringstream lines( before );
	for ( std::string line; std::getline( lines, line ); ) {
		if ( line.ends_with( '\r' ) ) {
			line.pop_back();
		}
		if ( line == wanted || line == LOCAL_FOLDER || line == "/" + wanted ) {
			text = "";
			return {};
		}
	}

	const bool hasLineEnd = before.empty() || before.ends_with( '\n' );
	text = ( hasLineEnd ? "" : "\n" ) + wanted + "\n";
	return FileChange( folder, name, before, text );
}

/*
================
Append
================
*/
static editResult_t<void> Append(
	const fs::path &path, const std::string &text ) {
	std::ofstream file( path, std::ios::binary | std::ios::app );

	file << text;
	file.close();
	if ( !file ) {
		return EditFail(
			EDIT_FILE_ERROR, "can't write the file", path.string() );
	}
	return {};
}

/*
================
idEditProject::Create
================
*/
editResult_t<std::vector<editFileChange_t>> idEditProject::Create(
	bool isDryRun ) {
	const fs::path  path = folder / FILE_NAME;
	std::error_code error;

	if ( content.empty() ) {
		content = ContentName( name );
	}
	if ( const auto checked = CheckContent(); !checked ) {
		return std::unexpected( checked.error() );
	}
	if ( fs::exists( path, error ) ) {
		return EditFail(
			EDIT_ALREADY_EXISTS, "there is a project already", path.string() );
	}

	const std::string json = idJson::Object( {
												 { "name", name },
												 { "game", game },
												 { "content", content },
												 { "startMap", startMap },
											 } )
								 .Write( true )
		+ "\n";

	std::string                   ignored;
	const editFileChange_t        ignoreChange = IgnoreLocalFolder( ignored );
	std::vector<editFileChange_t> files = {
		FileChange( folder, FILE_NAME, "", json ),
	};
	if ( !ignored.empty() ) {
		files.push_back( ignoreChange );
	}
	if ( isDryRun ) {
		return files;
	}

	fs::create_directories( folder / content, error );
	if ( error ) {
		return EditFail( EDIT_FILE_ERROR,
			"can't make the folder: " + error.message(),
			( folder / content ).string() );
	}

	return Append( path, json )
		.and_then( [&] {
			return ignored.empty() ? editResult_t<void>()
								   : Append( ignoreChange.file, ignored );
		} )
		.transform( [&] { return files; } );
}

idJson idEditProject::ToJson() const {
	return idJson::Object( {
		{ "path", idJson::FromUTF8( folder.string() ) },
		{ "name", name },
		{ "game", game },
		{ "content", content },
		{ "startMap", startMap },
	} );
}

/*
================
HasPaks
================
*/
static bool HasPaks( const fs::path &folder ) {
	std::error_code error;

	for ( const auto &entry : fs::directory_iterator( folder, error ) ) {
		if ( entry.path().extension() == ".pk4" ) {
			return true;
		}
	}
	return false;
}

bool EditData_IsValid( const fs::path &data ) {
	std::error_code error;

	return fs::is_directory( data / BASE_GAMEDIR, error )
		|| fs::is_directory( data / DEMO_GAMEDIR, error );
}

/*
================
EditData_Variables

The engine runs the demo by itself where there is nothing else (decision 16),
but only without an fs_game
================
*/
editVariables_t EditData_Variables(
	const fs::path &data, const idEditProject *project ) {
	editVariables_t variables = { { "fs_basepath", data.string() } };

	if ( !project ) {
		return variables;
	}

	variables.emplace_back( "fs_devpath", project->folder.string() );
	variables.emplace_back( "fs_game", project->content );

	if ( project->game != BASE_GAMEDIR ) {
		variables.emplace_back( "fs_game_base", project->game );
	} else if ( !HasPaks( data / BASE_GAMEDIR )
		&& HasPaks( data / DEMO_GAMEDIR ) ) {
		variables.emplace_back( "fs_game_base", DEMO_GAMEDIR );
	}
	return variables;
}
