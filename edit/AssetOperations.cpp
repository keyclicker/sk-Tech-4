// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <map>

#include "AssetPictures.h"
#include "AssetPlacement.h"
#include "EditAssets.h"
#include "EditSession.h"
#include "Operations.h"

/*
================
FindUses

What is in an asset: a decl, or a file of its own
================
*/
static editResult_t<editReferences_t> FindUses(
	const idEditDocuments &documents, const idEditDecls &decls,
	const editAsset_t &asset ) {
	if ( asset.type == ASSET_IMAGE ) {
		return editReferences_t();
	}
	if ( asset.type != ASSET_FILE ) {
		const editDeclPlace_t *place = decls.FindCanonical(
			EditDecl_TypeFromName( asset.type ), asset.name );

		return EditAssets_InDecl( *place->source->file, *place->decl );
	}

	if ( const idEditDocument *document =
			 documents.FindChanged( asset.name ) ) {
		return EditAssets_InFile( asset.name, document->Text().Bytes() );
	}

	const std::unique_ptr<idFile> file = EditFiles_Open( asset.name );
	if ( !file ) {
		return editReferences_t(); // an .ogg in place of a .wav
	}
	return EditFiles_Read( *file ).transform( [&]( const std::string &bytes ) {
		return EditAssets_InFile( asset.name, bytes );
	} );
}

/*
================
AssetReferences
================
*/
static editResult_t<idJson> AssetReferences(
	idEditSession &session, const idEditParms &parms ) {
	const auto opened = session.Decls();
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}
	const idEditDecls &decls = **opened;
	const idEditAssets assets( session.Documents(), decls );

	const std::string type = parms.GetString( "type" );
	const std::string name = parms.GetString( "name" );
	const editAsset_t asked = EditAsset_Make( type, name );
	const editAsset_t asset = assets.Resolve( asked );

	if ( !assets.Exists( asset ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no " + type + " \"" + name + "\"",
			.hint = "`sk4 decl list` and `sk4 file find` look for one" } );
	}

	const auto users = assets.UsersOf( asset );
	if ( !users ) {
		return std::unexpected( users.error() );
	}

	const auto uses = FindUses( session.Documents(), decls, asset );
	if ( !uses ) {
		return std::unexpected( uses.error() );
	}

	// each once, by name
	std::map<std::pair<std::string_view, std::string>, int> used;
	for ( const editReference_t &reference : uses->list ) {
		if ( reference.asset.type != ASSET_UNKNOWN ) {
			const editAsset_t real = assets.Resolve( reference.asset );
			used[{ real.type, real.name }]++;
		}
	}

	idJson uselist = idJson::Array();
	for ( const auto &[used, count] : used ) {
		uselist.Append( idJson::Object( {
			{ "type", used.first },
			{ "name", used.second },
			{ "exists", assets.Exists( { used.first, used.second } ) },
			{ "count", count },
		} ) );
	}

	idJson limits = idJson::Array();
	for ( const std::string &limit : EditAssets_Limits() ) {
		limits.Append( limit );
	}

	idJson result = idJson::Object( {
		{ "type", asset.type },
		{ "name", asset.name },
	} );
	EditAssets_SetUsers( result, *users );
	result.Set( "uses", std::move( uselist ) );
	result.Set( "limits", std::move( limits ) );
	return result;
}

/*
================
Asset_AddOperations
================
*/
void Asset_AddOperations( idEditOperationTable &table ) {
	std::vector<const char *> types;
	for ( const editDeclType_t &type : EditDecl_Types() ) {
		types.push_back( type.name );
	}
	types.push_back( ASSET_IMAGE.data() );
	types.push_back( ASSET_FILE.data() );

	table.Add( {
		.name = "asset.references",
		.help = "What refers to a decl, an image, a model, a sound or another "
				"file, and what it uses itself. Maps, decls, GUIs, scripts "
				"and models are searched, `limits` says what can't be found "
				"there.",
		.parms = {
			{ .name = "type",
				.help = "the type of a decl, `image`, or `file` for models, "
						"sounds, GUIs and maps",
				.type = EDIT_ENUM,
				.required = true,
				.positional = true,
				.values = std::move( types ) },
			{ .name = "name",
				.help = "of the decl, or the path of the file",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = AssetReferences,
	} );

	Asset_AddPictures( table );
	Asset_AddPlacement( table );
}
