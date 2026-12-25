// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../edit/EditMapQuery.h"
#include "Editor.h"

/*
==============================================================================

    What the editor does with an asset of the browser

==============================================================================
*/

std::vector<int> idEditor::ShownContents() const {
	std::vector<int> contents;
	for ( const idKitAreas::area_t area : areas.All() ) {
		contents.push_back( areas.Content( area ) );
	}
	return contents;
}

/*
================
idEditor::ToggleAssets

It takes the room of two views that are beside each other. They come back,
unless the user has made another window of it meanwhile
================
*/
void idEditor::ToggleAssets() {
	const auto find = [&]( int content ) -> std::optional<idKitAreas::area_t> {
		for ( const idKitAreas::area_t area : areas.All() ) {
			if ( areas.Content( area ) == content ) {
				return area;
			}
		}
		return std::nullopt;
	};

	if ( const auto shown = find( ASSETS ) ) {
		const auto behind = std::exchange( behindAssets, {} );
		if ( behind && behind->contents == ShownContents() ) {
			areas = behind->areas;
		} else {
			areas.SetContent( *shown, FRONT );
		}
		return;
	}

	constexpr content_t LEAST_NEEDED[] = { FRONT, SIDE, TOP, PROBLEMS, HISTORY,
		INSPECTOR, OUTLINER };
	const auto          place = std::ranges::find_if( LEAST_NEEDED,
				 [&]( content_t content ) { return find( content ).has_value(); } );
	if ( place == std::end( LEAST_NEEDED ) ) {
		return;
	}
	const idKitAreas         before = areas;
	const idKitAreas::area_t area = *find( *place );
	areas.SetContent( area, ASSETS );
	for ( const content_t view : { TOP, SIDE, FRONT } ) {
		const auto beside = find( view );
		if ( beside && areas.CanJoin( area, *beside ) ) {
			areas.Close( *beside );
			break;
		}
	}
	behindAssets = { before, ShownContents() };
}

// A material that is chosen is that of the next brush, too
void idEditor::DescribeAssets( idKit &ui ) {
	const auto event = assets->Describe( ui, [&]( const editorAsset_t &asset ) {
		idEditorAssets::use_t use;
		if ( asset.type == previewType_t::MATERIAL ) {
			use = { .label = "Paint",
				.tip = "Give the material to the brushes that are selected",
				.isPossible = !selection.Primitives().empty() };
		}
		return use;
	} );
	if ( !event ) {
		return;
	}
	if ( event->asset.type == previewType_t::MATERIAL ) {
		tool.material = Latin1ToUTF8( event->asset.name );
	}
	if ( event->type == editorAssetEvent_t::USE ) {
		soon.emplace_back(
			[this, asset = event->asset] { UseAsset( asset ); } );
	}
}

void idEditor::UseAsset( const editorAsset_t &asset ) {
	if ( asset.type == previewType_t::MATERIAL ) {
		SetMaterial( Latin1ToUTF8( asset.name ) );
	}
}

/*
================
AssetOf

A brush is known by its material, an entity by the model that it was given, and
otherwise by its class
================
*/
static std::optional<editorAsset_t> AssetOf(
	const idEditMap &map, editorItem_t item ) {
	constexpr std::string_view PARTICLE = ".prt";

	if ( item.IsPrimitive() ) {
		const auto materials = EditMap_Materials( map, 0, item.primitive );
		if ( materials.empty() ) {
			return std::nullopt;
		}
		return { { previewType_t::MATERIAL, materials.front() } };
	}

	const int         entity = map.IndexOf( item.id );
	const std::string model( map.Value( entity, "model" ) );
	const bool        isBrushes = map.NumPrimitives( entity ) > 0;
	if ( model.empty() || isBrushes ) {
		return { { previewType_t::ENTITY,
			std::string( map.ClassName( entity ) ) } };
	}
	if ( model.ends_with( PARTICLE ) ) {
		return { { previewType_t::PARTICLE,
			model.substr( 0, model.size() - PARTICLE.size() ) } };
	}
	return { { previewType_t::MODEL, model } };
}

void idEditor::ShowInAssets() {
	if ( selection.IsEmpty() ) {
		return;
	}
	const auto asset = AssetOf( level->Map(), selection.Active() );
	if ( !asset ) {
		return;
	}
	if ( !std::ranges::contains( ShownContents(), int{ ASSETS } ) ) {
		ToggleAssets();
	}
	if ( !assets->Show( *asset ) ) {
		Say( "The game has no " + Latin1ToUTF8( asset->name ) );
	}
}

/*
================
idEditor::WorkOnAssets

A picture can take longer than there is between two frames, so none is drawn
while something in a view follows the mouse
================
*/
bool idEditor::WorkOnAssets(
	const idKit &ui, const std::function<void( picture_t )> &setImage ) {
	constexpr double MILLISECONDS = 6.0; // of the 16 of a frame

	const bool isViewUsed = tool.IsBusy()
		|| std::ranges::any_of( viewports, [&]( const auto &entry ) {
			   return ui.IsHeld( entry.second.Node() );
		   } );
	if ( isViewUsed || !HasAssetWork() ) {
		return false;
	}
	const bool isNew = assets->Work(
		MILLISECONDS, [&]( kitImage_t image, const idKitPicture &picture ) {
			setImage( { image, &picture } );
		} );
	return isNew || HasAssetWork();
}
