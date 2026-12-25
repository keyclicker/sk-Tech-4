// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <set>

#include "../edit/EditIngredients.h"
#include "../edit/EditSession.h"
#include "EditorPictures.h"

/*
==============================================================================

    The asset browser

    All materials, models, entities and particles of the game by the look, to
    find one without knowing its name. What the user does with one is up to
    the editor.

    A game has thousands of them, so whether one lacks a file is found out
    bit by bit. The grid only grows at its end meanwhile, and nothing jumps.

==============================================================================
*/

// as `edit/` calls it: `material`, `model`, `entityDef` or `particle`
std::string_view EditorAsset_KindOf( previewType_t type );

struct editorAssetEvent_t {
	enum type_t : uint8_t {
		CHOOSE,
		USE, // a double click, enter or the button

		// The mouse takes it along, and lets it go. The first one comes in
		// every description until then
		DRAG,
		DROP
	};

	type_t        type = CHOOSE;
	editorAsset_t asset;
	uint8_t       modifiers = 0;
};

class idEditorAssets {
public:
	idEditorAssets( idEditSession &session, const idKitDevice &device );

	// The window is described from the start, maybe without this
	void Begin() {
		isShown = false;
		pictures.Begin();
	}

	// What can be done with the one that is chosen: a word for the button, or
	// none
	struct use_t {
		std::string_view label;
		std::string_view tip;
		bool             isPossible = false;
	};
	using useOf_t = std::function<use_t( const editorAsset_t &asset )>;
	std::optional<editorAssetEvent_t> Describe(
		idKit &ui, const useOf_t &useOf );

	// Go to one and choose it. False if there is no such asset
	bool Show( const editorAsset_t &asset );

	// A door has no shape without brushes
	bool NeedsBrushes( const editorAsset_t &asset ) const;
	// How large it is around its origin. Nothing if that says little, as of
	// smoke, or if it isn't known yet
	idBounds BoundsOf( const editorAsset_t &asset ) const;
	// may be KIT_NO_IMAGE
	kitImage_t PictureOf( const editorAsset_t &asset ) const;

	// the one that the user has clicked on last, of the kind that is shown
	std::optional<editorAsset_t> Chosen() const;

	// Look for files and draw pictures for so many milliseconds. True if
	// something is to be described again
	bool HasWork() const;
	bool Work( double milliseconds, const idEditorPictures::setImage_t &set );

private:
	enum class state_t : uint8_t {
		UNKNOWN,
		WHOLE,
		LACKING // a file, or what a thing in a level needs
	};
	struct asset_t {
		std::string name;
		std::string label; // UTF-8
		std::string folder;
		state_t     state = state_t::UNKNOWN;
	};
	struct folder_t {
		std::string path; // `textures/base_wall/`, all is empty
		std::string label;
		int         num = 0; // of those that can be shown
	};

	// what there is of a kind, and how the user looks at it
	struct kind_t {
		std::vector<asset_t>  assets; // by name
		bool                  isRead = false;
		int                   numLooked = 0; // from the first one on
		std::vector<folder_t> folders;
		idKitOutline          outline; // of the folders
		std::set<std::string> open;    // folders
		std::string           folder;
		int                   chosen = -1;
	};

	idEditDecls                      decls;
	idEditAssets                     files;
	std::optional<idEditIngredients> ingredients;
	idEditorPictures                 pictures;
	std::map<previewType_t, kind_t>  kinds;
	previewType_t                    type = previewType_t::MATERIAL;
	std::string                      error;
	std::string                      search;
	bool                             hasAll = false; // those that lack too
	bool                             isShown = false;
	std::optional<int>               revealed; // an asset to scroll to
	bool                             isFolderRevealed = false;

	// what the grid shows. Those that fit to the search, and of them the ones
	// that are known not to lack anything
	std::vector<int> fitting;
	std::vector<int> shown;
	size_t           numKnown = 0; // of `fitting`

	kind_t &Kind() { return kinds[type]; }
	const kind_t &Kind() const { return kinds.at( type ); }

	void Read();
	void Find();
	void Look( asset_t &asset );
	bool LookFurther( double milliseconds );
	void MakeFolders();
	void GoToFolder( const std::string &path );
	editorAsset_t AssetAt( int index ) const;

	void DescribeHead( idKit &ui );
	void DescribeFolders( idKit &ui );
	void DescribeTile( idKit &ui, int index, idKitItem &item );
	std::optional<editorAssetEvent_t> DescribeGrid( idKit &ui );
	std::optional<editorAssetEvent_t> DescribeChosen(
		idKit &ui, const useOf_t &useOf );
};
