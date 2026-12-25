// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "EditDecls.h"
#include "EditPrimitive.h"

/*
==============================================================================

    What refers to what

    Finds the names of decls, images, models and other files in a text, and
    where they are. Which word is followed by a name, and of what, is up to the
    parsers of the engine and the game: the tables in EditAssets.cpp are taken
    from there.

    A name without such a word may be one or not: a string of a script, a key
    that only a script knows. It has no type, and nobody should change it
    without a look.

==============================================================================
*/

// besides the names of the decl types
inline constexpr std::string_view ASSET_IMAGE = "image"; // no extension
inline constexpr std::string_view ASSET_FILE = "file";
// what may be a name, with slashes, in lower case and with its extension
inline constexpr std::string_view ASSET_UNKNOWN;

struct editAsset_t {
	std::string_view type;
	std::string      name; // as the engine compares it

	bool operator==( const editAsset_t & ) const = default;
};

editAsset_t EditAsset_Make( std::string_view type, std::string_view name );
// What the key `model` of an entity names: a decl, a particle or a file
editAsset_t EditAsset_OfModel( std::string_view name );
// One of those that EditAssets_Find has found
editAsset_t EditAsset_OfKind( std::string_view kind, std::string_view name );

// What a key of an entity says to name one of a kind: a particle in `model` is
// `smoke.prt`. Nothing if the key doesn't name such a thing
std::optional<std::string> EditAsset_InKey(
	std::string_view key, std::string_view kind, const std::string &name );

// The names of a kind that a pattern fits to. A kind is a type of decls, and
// models are the files that the renderer can load as well
std::vector<std::string> EditAssets_Find( const idEditDecls &decls,
	std::string_view kind, std::string_view pattern = "*" );

struct editReference_t {
	editAsset_t asset;
	std::string key;   // the word in front of it
	int         owner; // in editReferences_t, -1 if there is none
	mapRange_t  range; // without quotes and extension, empty if it is a part
	                   // of something that can't be replaced
};

struct editReferences_t {
	std::vector<std::string>     owners; // `entityDef light`, `entity #3`
	std::vector<editReference_t> list;   // in the order of the text

	// The engine stops at something in the text, and so did we
	bool isCutOff = false;
};

// The references in a file. The path says what kind of file it is
editReferences_t EditAssets_InFile(
	const std::string &path, const std::string &text );
// The same for one decl of a file
editReferences_t EditAssets_InDecl(
	const idEditDeclFile &file, const editDecl_t &decl );

// A sentence for each kind of reference that can't be found
std::vector<std::string> EditAssets_Limits();

// a file that refers to an asset
struct editUser_t {
	std::string      path;
	std::string      text;
	editReferences_t references; // to the asset, or of no type
};

// `usedBy`, and what may be: `maybe` and files that end early, `cutOff`
void EditAssets_SetUsers(
	idJson &result, const std::vector<editUser_t> &users );

class idEditAssets {
public:
	idEditAssets( const idEditDocuments &documents, const idEditDecls &decls )
		: documents( documents ), decls( decls ) {}

	// Whether the engine would find it. What the engine makes itself, `_white`
	// for one, is there
	bool Exists( const editAsset_t &asset ) const;

	// A material without a decl is an image with that name, a sound shader is
	// a sound file. Everything else is what it is
	editAsset_t Resolve( const editAsset_t &asset ) const;

	// The references of a type to what the engine wouldn't find. Images that
	// only an editor shows don't count
	std::vector<editReference_t> MissingOf(
		const editReferences_t &references ) const;

	// The images that stand for a material, the best one first: that for
	// editors, that of its color, any other of its surface
	std::vector<std::string> ImagesOf( std::string_view material ) const;
	// How large id's editor makes a material when it is new on a brush: two
	// texels of its image are a unit. Nothing if there is no image
	std::optional<editTextureSize_t> TextureSizeOf(
		std::string_view material ) const;

	// Files with the name of an asset in them, and where
	editResult_t<std::vector<editUser_t>> UsersOf(
		const editAsset_t &asset ) const;

private:
	const idEditDocuments &documents;
	const idEditDecls     &decls;

	std::vector<std::string> FilesToSearch() const;
	bool HasFile( const std::string &path ) const;
};
