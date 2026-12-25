// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "AssetPlacement.h"
#include "EditAssets.h"
#include "EditModels.h"
#include "EditReferences.h"
#include "MapParms.h"

/*
================
EditClass_NeedsBrushes

id's editor asks for a size with "?". A model makes up for it
================
*/
bool EditClass_NeedsBrushes(
	const idEditDecls &decls, std::string_view className ) {
	const editDeclPlace_t *place = decls.Find( DECL_ENTITYDEF, className );
	if ( !place ) {
		return false;
	}

	bool hasOpenSize = false;
	bool hasModel = false;
	for ( const editInheritedKey_t &key : decls.Inherit( *place ).keys ) {
		hasOpenSize |= EditText_Equal( key.key, "editor_mins" )
			&& key.value.starts_with( '?' );
		hasModel |= EditText_Equal( key.key, "model" ) && !key.value.empty();
	}
	return hasOpenSize && !hasModel;
}

/*
================
PlaceClass
================
*/
static editResult_t<editPlaced_t> PlaceClass(
	const idEditDecls &decls, const std::string &name ) {
	if ( EditClass_NeedsBrushes( decls, name ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
			.message = "a " + name + " has the shape of its brushes",
			.hint = "`sk4 entity create`, then `sk4 brush create --entity`, or "
					"`sk4 brush assign` for brushes that are there" } );
	}
	return editPlaced_t{ .className = name };
}

/*
================
PlaceModel

A decl has a skeleton, and stands as its first animation begins. A file is a
part of the scenery
================
*/
static editResult_t<editPlaced_t> PlaceModel(
	const idEditDecls &decls, const editAsset_t &model ) {
	constexpr std::string_view SKELETON = ".md5mesh";

	if ( model.type == ASSET_FILE ) {
		if ( model.name.ends_with( SKELETON ) ) {
			return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
				.message = "the game can't show \"" + model.name
					+ "\" without a decl for its animations",
				.hint = "`sk4 asset references file` has the decls of the "
						"type `model` that use it" } );
		}
		return editPlaced_t{ .className = "func_static",
			.keys = { { "model", model.name } } };
	}

	editPlaced_t placed = { .className = "func_animate",
		.keys = { { "model", model.name } } };
	const auto   animations = EditModel_AnimationsOf( decls, model.name );
	const auto   idle = std::ranges::find_if(
        animations, []( const editAnimation_t &animation ) {
            return EditText_Equal( animation.name, "idle" );
        } );
	if ( idle != animations.end() ) {
		placed.keys.emplace_back( "anim", idle->name );
	} else if ( !animations.empty() ) {
		placed.keys.emplace_back( "anim", animations.front().name );
	}
	return placed;
}

/*
================
EditAsset_ToPlace
================
*/
editResult_t<editPlaced_t> EditAsset_ToPlace(
	const idEditDecls &decls, std::string_view kind, const std::string &name ) {
	const editAsset_t asset = EditAsset_OfKind( kind, name );
	if ( asset.type == ASSET_FILE
			? !EditFiles_Open( asset.name )
			: !decls.FindCanonical(
				  EditDecl_TypeFromName( asset.type ), asset.name ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message =
				"there is no " + std::string( kind ) + " \"" + name + "\"",
			.hint = "`sk4 asset sheet` shows what there is" } );
	}

	auto placed = asset.type == EditDecl_TypeName( DECL_ENTITYDEF )
		? PlaceClass( decls, name )
		: asset.type == EditDecl_TypeName( DECL_PARTICLE )
		? editPlaced_t{ .className = "func_emitter",
			  .keys = { { "model",
				  *EditAsset_InKey( "model", "particle", name ) } } }
		: PlaceModel( decls, asset );

	if ( placed && !decls.Find( DECL_ENTITYDEF, placed->className ) ) {
		return EditFail( EDIT_NOT_FOUND,
			"the game has no " + placed->className + " that could show it" );
	}
	return placed;
}

/*
================
AssetPlace
================
*/
static editResult_t<idJson> AssetPlace(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}
	auto placed = EditAsset_ToPlace(
		**decls, parms.GetString( "type" ), parms.GetString( "name" ) );
	if ( !placed ) {
		return std::unexpected( placed.error() );
	}

	const idVec3 origin = parms.GetVector( "origin" );
	placed->keys.emplace_back(
		"origin", va( "%g %g %g", origin.x, origin.y, origin.z ) );

	return OpenMap( session, parms ).and_then( [&]( idEditMap *map ) {
		return map->CreateEntity( placed->className, placed->keys )
			.transform( [&]( int entity ) {
				idJson keys = idJson::Object();
				for ( const auto &[key, value] : map->Keys( entity ) ) {
					keys.Set( key, value );
				}
				return idJson::Object( {
					{ "entity", map->Address( entity ) },
					{ "class", placed->className },
					{ "keys", std::move( keys ) },
				} );
			} );
	} );
}

/*
================
Asset_AddPlacement
================
*/
void Asset_AddPlacement( idEditOperationTable &table ) {
	table.Add( {
		.name = "asset.place",
		.help = "Put an asset into a map: an entity of a class, or one that "
				"shows a model or a particle. The file of a model gets a "
				"`func_static`, a decl of the type `model` a `func_animate` "
				"that stands idle, a particle a `func_emitter`.",
		.parms = { MapParm(),
			{ .name = "type",
				.help = "what it is",
				.type = EDIT_ENUM,
				.required = true,
				.positional = true,
				.values = { "model", "entityDef", "particle" } },
			{ .name = "name",
				.help = "of the decl, or the path of a model",
				.required = true,
				.positional = true },
			{ .name = "origin",
				.help = "where it is",
				.type = EDIT_VECTOR,
				.required = true } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = AssetPlace,
	} );
}
