// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <functional>

#include "EditAssets.h"
#include "EditLexer.h"
#include "EditModels.h"
#include "EditReferences.h"

/*
================
VisitAncestors

Call a function for a decl and for those that it inherits, until it is true
================
*/
static void VisitAncestors( const idEditDecls &decls, std::string name,
	const std::function<bool( const editDeclPlace_t &place,
		const editReferences_t                      &uses )> &isDone ) {
	constexpr int MAX_DEPTH = 32; // one can inherit from itself

	for ( int i = 0; i < MAX_DEPTH; i++ ) {
		const editDeclPlace_t *place = decls.Find( DECL_MODELDEF, name );
		if ( !place ) {
			return;
		}
		const editReferences_t uses =
			EditAssets_InDecl( *place->source->file, *place->decl );
		if ( isDone( *place, uses ) ) {
			return;
		}

		name.clear();
		for ( const editReference_t &reference : uses.list ) {
			if ( EditText_Equal( reference.key, "inherit" ) ) {
				name = reference.asset.name;
			}
		}
	}
}

/*
================
EditModel_MeshOf
================
*/
std::string EditModel_MeshOf( const idEditDecls &decls, std::string name ) {
	std::string mesh;

	VisitAncestors( decls, std::move( name ),
		[&]( const editDeclPlace_t &, const editReferences_t &uses ) {
			const auto found = std::ranges::find_if(
				uses.list, []( const editReference_t &reference ) {
					return EditText_Equal( reference.key, "mesh" );
				} );
			if ( found == uses.list.end() ) {
				return false;
			}
			mesh = found->asset.name;
			return true;
		} );
	return mesh;
}

/*
================
EditModel_AnimationsOf
================
*/
std::vector<editAnimation_t> EditModel_AnimationsOf(
	const idEditDecls &decls, std::string name ) {
	std::vector<editAnimation_t> animations;

	VisitAncestors( decls, std::move( name ),
		[&]( const editDeclPlace_t &place, const editReferences_t & ) {
			const mapRange_t &body = place.decl->body;
			idEditLexer       src(
                place.source->file->Text().Bytes(), body.begin, body.end );
			idToken token;

			while ( src.Read( token ) ) {
				if ( token.Icmp( "anim" ) || !src.Read( token ) ) {
					continue;
				}
				const std::string known = token.c_str();
				if ( src.ReadOnLine( token )
					&& !std::ranges::contains(
						animations, known, &editAnimation_t::name ) ) {
					animations.push_back( { known,
						EditAsset_Make( ASSET_FILE, token.c_str() ).name } );
				}
			}
			return false;
		} );
	return animations;
}
