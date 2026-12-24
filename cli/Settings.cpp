// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../sys/sys_tool.h"
#include "Settings.h"

namespace fs = std::filesystem;

/*
================
ReadConfiguration

"data" in ~/.config/sktech4/sk4.json, empty if there is no such file
================
*/
static std::expected<fs::path, editError_t> ReadConfiguration() {
	const fs::path path =
		fs::path( Sys_ConfigFolder() ) / "sktech4" / "sk4.json";
	std::ifstream file( path, std::ios::binary );

	if ( !file ) {
		return fs::path();
	}

	const std::string text( std::istreambuf_iterator<char>( file ), {} );
	const auto        invalid = [&]( std::string message, int line = 0 ) {
        return std::unexpected( editError_t{
            EDIT_INVALID_FILE, std::move( message ), path.string(), line } );
	};

	const auto json = idJson::Parse( text );
	if ( !json ) {
		return invalid( json.error().message, json.error().line );
	}

	const idJson *data = json->IsObject() ? json->Find( "data" ) : nullptr;
	if ( !data || !data->IsString() ) {
		return invalid( "it has to be {\"data\": \"<folder>\"}" );
	}
	return path.parent_path() / data->GetUTF8();
}

/*
================
FindProject

The folder with a project.json that is closest to the current one, empty if
there is none
================
*/
static fs::path FindProject() {
	std::error_code error;

	for ( fs::path folder = fs::current_path( error );;
		folder = folder.parent_path() ) {
		if ( fs::exists( folder / idEditProject::FILE_NAME, error ) ) {
			return folder;
		}
		if ( folder == folder.parent_path() ) {
			return {};
		}
	}
}

std::expected<editSettings_t, editError_t> FindSettings(
	const commandLine_t &line ) {
	editSettings_t settings;

	const char *environment = getenv( "SKTECH4_DATA" );
	if ( line.data ) {
		settings.data = *line.data;
		settings.dataSource = "--data";
	} else if ( environment && environment[0] ) {
		settings.data = environment;
		settings.dataSource = "SKTECH4_DATA";
	} else {
		const auto data = ReadConfiguration();
		if ( !data ) {
			return std::unexpected( data.error() );
		}
		settings.data = *data;
		settings.dataSource = "configuration";
	}
	if ( !settings.data.empty() ) {
		settings.data = fs::absolute( settings.data ).lexically_normal();
	}

	settings.project = line.project
		? fs::absolute( *line.project ).lexically_normal()
		: FindProject();
	settings.saving = line.isDryRun ? EDIT_SAVE_NEVER
		: line.isAtomic             ? EDIT_SAVE_AT_END
									: EDIT_SAVE_EACH;
	settings.author = "sk4";
	settings.programs = fs::path( Sys_EXEPath() ).parent_path();
	return settings;
}
