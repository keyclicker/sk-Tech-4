// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <array>
#include <functional>

#include "EditIngredients.h"
#include "EditMedia.h"
#include "EditModels.h"
#include "EditReferences.h"

static size_t HashOf( std::string_view text ) {
	return std::hash<std::string_view>()( text );
}

/*
================
idEditIngredients::Add
================
*/
bool idEditIngredients::Add( const editAsset_t &asset ) {
	const editAsset_t real = assets.Resolve( asset );
	const std::string key = std::string( real.type ) + " " + real.name;

	// something may refer to itself, and that isn't what it lacks
	const auto [known, isNew] = isComplete.try_emplace( key, true );
	if ( !isNew ) {
		return known->second;
	}

	bool result = false;
	if ( real.type == ASSET_IMAGE ) {
		result = AddImage( real.name );
	} else if ( real.type == ASSET_FILE ) {
		result = AddFile( real.name );
	} else if ( const editDeclPlace_t *place = decls.FindCanonical(
					EditDecl_TypeFromName( real.type ), real.name ) ) {
		states[key] = std::to_string( HashOf( place->Text() ) );
		result = AddDecl( *place );
	} else {
		states[key] = "";
	}

	isComplete[key] = result;
	return result;
}

/*
================
idEditIngredients::AddImage

What the engine makes itself has no file. A cube has only sides, they don't
matter if there is an image with the name itself
================
*/
bool idEditIngredients::AddImage( const std::string &name ) {
	constexpr int NUM_PLAIN = 3; // compressed, .tga and .jpg

	const std::vector<std::string> paths = EditImage_Paths( name );

	bool isFound = false;
	for ( size_t i = 0; i < paths.size(); i++ ) {
		if ( i == NUM_PLAIN && isFound ) {
			break;
		}
		std::string &state = states["file " + paths[i]];
		state = EditFiles_State( paths[i] );
		isFound |= !state.empty();
	}
	return isFound || name.starts_with( '_' );
}

/*
================
idEditIngredients::AddFile

A model has materials
================
*/
bool idEditIngredients::AddFile( const std::string &path ) {
	std::string &state = states["file " + path];
	state = EditFiles_State( path );
	if ( state.empty() ) {
		return false;
	}

	const std::string extension = std::filesystem::path( path ).extension();
	if ( !std::ranges::contains(
			 std::array{ ".lwo", ".ase", ".md5mesh" }, extension ) ) {
		return true;
	}

	const auto bytes = EditFiles_Read( *EditFiles_Open( path ) );
	if ( !bytes ) {
		return false;
	}
	bool hasAll = true;
	for ( const editReference_t &reference :
		EditAssets_InFile( path, *bytes ).list ) {
		hasAll &= Add( reference.asset );
	}
	return hasAll;
}

/*
================
idEditIngredients::AddDecl
================
*/
bool idEditIngredients::AddDecl( const editDeclPlace_t &place ) {
	if ( place.decl->type == DECL_ENTITYDEF ) {
		return AddEntityDef( place );
	}
	if ( place.decl->type == DECL_MODELDEF ) {
		return AddModel( place );
	}

	// an image for the list of an editor is no loss
	bool hasAll = true;
	for ( const editReference_t &reference :
		EditAssets_InDecl( *place.source->file, *place.decl ).list ) {
		if ( reference.asset.type != ASSET_UNKNOWN ) {
			hasAll &= Add( reference.asset )
				|| EditText_Equal( reference.key, "qer_editorimage" );
		}
	}
	return hasAll;
}

/*
================
idEditIngredients::AddEntityDef

The model that it has in the end, with the skin
================
*/
bool idEditIngredients::AddEntityDef( const editDeclPlace_t &place ) {
	const editInheritance_t inheritance = decls.Inherit( place );
	for ( const std::string &ancestor : inheritance.ancestors ) {
		states["entityDef " + ancestor] = std::to_string(
			HashOf( decls.Find( DECL_ENTITYDEF, ancestor )->Text() ) );
	}

	bool hasModel = true;
	for ( const editInheritedKey_t &key : inheritance.keys ) {
		if ( EditText_Equal( key.key, "model" ) ) {
			hasModel = Add( EditAsset_OfModel( key.value ) );
		} else if ( EditText_Equal( key.key, "skin" ) ) {
			Add( EditAsset_Make( "skin", key.value ) );
		}
	}
	return hasModel;
}

/*
================
idEditIngredients::AddModel

The game takes none of it if the mesh or an animation is missing
================
*/
bool idEditIngredients::AddModel( const editDeclPlace_t &place ) {
	bool hasAll = !EditModel_MeshOf( decls, place.decl->name ).empty();

	for ( const editReference_t &reference :
		EditAssets_InDecl( *place.source->file, *place.decl ).list ) {
		if ( EditText_Equal( reference.key, "skin" ) ) {
			Add( reference.asset );
		}
		for ( const char *key : { "inherit", "mesh", "anim" } ) {
			if ( EditText_Equal( reference.key, key ) ) {
				hasAll &= Add( reference.asset );
			}
		}
	}
	return hasAll;
}
