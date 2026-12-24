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
static idJson ToJson( const editImageHeader_t &header ) {
	idJson json = idJson::Object( {
		{ "format", header.format },
		{ "width", header.width },
		{ "height", header.height },
		{ "alpha", header.hasAlpha },
		{ "levels", header.numLevels },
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
ImageInfo
================
*/
static editResult_t<idJson> ImageInfo(
	idEditSession &session, const idEditParms &parms ) {
	const std::string name =
		EditAsset_Make( ASSET_IMAGE, parms.GetString( "name" ) ).name;
	idJson files = idJson::Array();

	for ( const std::string &path : EditImage_Paths( name ) ) {
		const std::unique_ptr<idFile> file = EditFiles_Open( path );
		if ( !file ) {
			continue;
		}
		const auto bytes = EditFiles_Read( *file );
		if ( !bytes ) {
			return std::unexpected( bytes.error() );
		}

		idJson info = ToJson( EditImage_ReadHeader( path, *bytes ) );
		info.Set( "path", path );
		info.Set( "bytes", bytes->size() );
		info.Set( "origin", EditFiles_Origin( *file ).ToJson() );
		files.Append( std::move( info ) );
	}

	if ( files.GetArray().empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no image \"" + name + "\"",
			.hint =
				"`sk4 file find \"*.tga\"` and `\"dds/*\"` look for one" } );
	}
	return idJson::Object( {
		{ "name", name },
		{ "files", std::move( files ) },
	} );
}

/*
================
Image_AddOperations
================
*/
void Image_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "image.info",
		.help = "The files of an image, their format and size. The engine "
				"takes the first that it can use: the compressed one in `dds/` "
				"if the source isn't newer, but not for bump maps and lights, "
				"then the .tga, then the .jpg. A cube has a file for each "
				"side.",
		.parms = { { .name = "name",
			.help = "as a material names it, like "
					"`textures/base_wall/lfwall13f3`",
			.required = true,
			.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.function = ImageInfo,
	} );
}
