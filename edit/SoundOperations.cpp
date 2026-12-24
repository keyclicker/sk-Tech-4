// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditAssets.h"
#include "EditMedia.h"
#include "EditSession.h"
#include "Operations.h"

/*
================
ToJson
================
*/
static idJson ToJson( const editSoundHeader_t &header ) {
	idJson json = idJson::Object( {
		{ "format", header.format },
		{ "channels", header.numChannels },
		{ "sampleRate", header.sampleRate },
		{ "seconds", std::round( header.seconds * 1000 ) / 1000 },
	} );

	if ( header.bits ) {
		json.Set( "bits", header.bits );
	}
	if ( !header.problem.empty() ) {
		json.Set( "problem", header.problem );
	}
	return json;
}

/*
================
FileInfo

A sound shader can name a file that isn't there
================
*/
static editResult_t<idJson> FileInfo( const std::string &name ) {
	for ( const std::string &path : EditSound_Paths( name ) ) {
		const std::unique_ptr<idFile> file = EditFiles_Open( path );
		if ( !file ) {
			continue;
		}

		return EditFiles_Read( *file ).transform(
			[&]( const std::string &bytes ) {
				idJson info = ToJson( EditSound_ReadHeader( path, bytes ) );
				info.Set( "path", path );
				info.Set( "bytes", bytes.size() );
				info.Set( "origin", EditFiles_Origin( *file ).ToJson() );
				return info;
			} );
	}
	return idJson::Object( {
		{ "path", name },
		{ "problem", "there is no such file" },
	} );
}

/*
================
SoundInfo
================
*/
static editResult_t<idJson> SoundInfo(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	const editAsset_t asked =
		EditAsset_Make( ASSET_FILE, parms.GetString( "name" ) );
	const editDeclPlace_t *shader = ( *decls )->Find( DECL_SOUND, asked.name );
	std::vector<std::string> names;

	if ( shader ) {
		const editReferences_t uses =
			EditAssets_InDecl( *shader->source->file, *shader->decl );
		for ( const editReference_t &reference : uses.list ) {
			if ( reference.asset.type == ASSET_FILE ) {
				names.push_back( reference.asset.name );
			}
		}
	} else if ( idEditAssets( session.Documents(), **decls ).Exists( asked ) ) {
		names.push_back( asked.name );
	} else {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no sound \"" + asked.name + "\"",
			.hint = "`sk4 decl list --type sound` and `sk4 file find "
					"\"sound/*\"` look for one" } );
	}

	idJson files = idJson::Array();
	for ( const std::string &name : names ) {
		auto info = FileInfo( name );
		if ( !info ) {
			return info;
		}
		files.Append( std::move( *info ) );
	}
	return idJson::Object( {
		{ "name", shader ? shader->decl->name : asked.name },
		{ "files", std::move( files ) },
	} );
}

/*
================
Sound_AddOperations
================
*/
void Sound_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "sound.info",
		.help = "The files of a sound, their format and length. An .ogg takes "
				"the place of a .wav with the same name.",
		.parms = { { .name = "name",
			.help = "a decl of the type `sound`, or a file like "
					"`sound/a.wav`",
			.required = true,
			.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.function = SoundInfo,
	} );
}
