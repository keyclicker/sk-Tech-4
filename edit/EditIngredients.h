// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <string>
#include <unordered_map>

#include "EditAssets.h"

/*
==============================================================================

    What a picture of an asset is made of

    The decls and files that one sees in it, those that they refer to, and in
    which state each of them is. Two pictures with the same ingredients are the
    same.

==============================================================================
*/

// By type and name. A text that differs when the thing does, and is empty if
// there is no such thing
using editStates_t = std::map<std::string, std::string>;

class idEditIngredients {
public:
	idEditIngredients( const idEditDecls &decls, const idEditAssets &assets )
		: decls( decls ), assets( assets ) {}

	// Add an asset with all that belongs to it. False if something is missing
	// that one would see: the asset itself, a mesh, an image
	bool Add( const editAsset_t &asset );

	const editStates_t &States() const { return states; }

private:
	const idEditDecls  &decls;
	const idEditAssets &assets;

	editStates_t                          states;
	std::unordered_map<std::string, bool> isComplete; // by type and name

	bool AddImage( const std::string &name );
	bool AddFile( const std::string &path );
	bool AddDecl( const editDeclPlace_t &place );
	bool AddEntityDef( const editDeclPlace_t &place );
	bool AddModel( const editDeclPlace_t &place );
};
