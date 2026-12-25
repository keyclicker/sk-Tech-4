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
		const bool hasBrushes = !selection.Primitives().empty();
		if ( asset.type == previewType_t::MATERIAL ) {
			return idEditorAssets::use_t{ .label = "Paint",
				.tip = "Give the material to the brushes that are selected",
				.isPossible = hasBrushes };
		}
		if ( assets->NeedsBrushes( asset ) ) {
			return idEditorAssets::use_t{ .label = "Make it",
				.tip = "Of the brushes that are selected: they are its shape",
				.isPossible = hasBrushes };
		}
		return idEditorAssets::use_t{ .label = "Place",
			.tip = "In the middle of the view that was used last. Or drag its "
				   "picture into one",
			.isPossible = true };
	} );
	if ( !event ) {
		return;
	}

	const editorAsset_t &asset = event->asset;
	switch ( event->type ) {
		case editorAssetEvent_t::CHOOSE:
			if ( asset.type == previewType_t::MATERIAL ) {
				tool.material = Latin1ToUTF8( asset.name );
			}
			break;
		case editorAssetEvent_t::USE:
			soon.emplace_back( [this, asset] { UseAsset( asset ); } );
			break;
		case editorAssetEvent_t::DRAG:
			Carry( ui, asset, event->modifiers & KIT_CTRL );
			DescribeCarried( ui );
			break;
		case editorAssetEvent_t::DROP:
			Carry( ui, asset, event->modifiers & KIT_CTRL );
			soon.emplace_back( [this] { FinishCarry(); } );
			break;
	}
}

/*
================
idEditor::PlaceOn

A point for the origin of an asset, so that it touches what is seen at a pixel:
it stands on a floor and hangs at a ceiling
================
*/
idVec3 idEditor::PlaceOn( const idEditorViewport &viewport, kitVec_t pixel,
	const editorAsset_t &asset, float step ) const {
	const editorRay_t ray = viewport.camera.RayAt( pixel );
	const auto        surface =
        viewport.camera.IsFlat() ? std::nullopt : level->Surface( ray );
	if ( !surface ) {
		return PlaceIn( viewport, pixel, step );
	}

	const idVec3 hit = ray.At( surface->distance );
	const idVec3 normal = surface->normal;
	int          away = 0; // the axis that the surface faces most
	for ( int i = 1; i < 3; i++ ) {
		away = std::abs( normal[i] ) > std::abs( normal[away] ) ? i : away;
	}

	// along the surface it is on the grid, and then as high as that is there
	idVec3 point = hit;
	for ( int i = 0; i < 3; i++ ) {
		if ( i != away ) {
			point[i] = EditorSnap_Round( hit[i], step );
			point[away] -= normal[i] * ( point[i] - hit[i] ) / normal[away];
		}
	}
	const idBounds bounds = assets->BoundsOf( asset );
	point[away] -= normal[away] > 0.0f ? bounds[0][away] : bounds[1][away];
	return point;
}

/*
================
idEditor::CallsFor

What an asset does at a pixel. A material is for the brush there, or for the
face if the tool selects those, and for all that are selected if it is one of
them
================
*/
std::vector<editCall_t> idEditor::CallsFor( const editorAsset_t &asset,
	const idEditorViewport &viewport, kitVec_t pixel, float step ) const {
	if ( asset.type != previewType_t::MATERIAL ) {
		return { { "asset.place",
			idJson::Object( { { "map", level->Path() },
				{ "type", EditorAsset_KindOf( asset.type ) },
				{ "name", asset.name },
				{ "origin", PlaceOn( viewport, pixel, asset, step ) } } ) } };
	}

	const std::vector<editorItem_t> hits = HitsAt( viewport, pixel );
	if ( hits.empty() || hits.front().IsEntity() ) {
		return {};
	}
	idEditorSelection painted;
	painted.Set( std::vector<editorItem_t>{ hits.front() } );
	if ( selection.Contains( hits.front() ) ) {
		painted = selection;
	}
	return PaintCalls( painted, Latin1ToUTF8( asset.name ) );
}

static std::string StepName( const editorAsset_t &asset ) {
	return ( asset.type == previewType_t::MATERIAL ? "Paint with " : "Add " )
		+ Latin1ToUTF8( asset.name );
}

// The button or a double click
void idEditor::UseAsset( const editorAsset_t &asset ) {
	const std::string name = Latin1ToUTF8( asset.name );
	if ( asset.type == previewType_t::MATERIAL ) {
		SetMaterial( name );
		return;
	}
	if ( assets->NeedsBrushes( asset ) ) {
		if ( selection.Primitives().empty() ) {
			Say( "Select the brushes that are to be a " + name );
		} else {
			MakeEntity( name );
		}
		return;
	}

	if ( viewports.empty() ) {
		Say( "Open a view, to say where" );
		return;
	}
	const auto last = viewports.find( lastArea );
	const auto found = last != viewports.end() ? last : viewports.begin();
	const idEditorViewport &viewport = found->second;
	const kitVec_t          middle = { viewport.camera.Width() * 0.5f,
				 viewport.camera.Height() * 0.5f };
	if ( const auto made = Do( StepName( asset ),
			 CallsFor( asset, viewport, middle, SnapStep() ) ) ) {
		SelectNew( *made );
	}
}

/*
==============================================================================

    By the mouse, from the browser into a view

==============================================================================
*/

void idEditor::Carry(
	const idKit &ui, const editorAsset_t &asset, bool isFree ) {
	isCarried = true;
	if ( !carry ) {
		carry = std::make_unique<idEditorCarry>(
			session, asset, StepName( asset ) );
	}

	const kitVec_t          mouse = ui.Mouse();
	std::vector<editCall_t> calls;
	for ( const auto &[area, viewport] : viewports ) {
		const kitNode_t *node = ui.Last( viewport.Node() );
		if ( node && node->rect.Contains( mouse ) ) {
			calls = CallsFor( asset, viewport,
				{ mouse.x - node->rect.x, mouse.y - node->rect.y },
				SnapStep( isFree ) );
			lastArea = area;
		}
	}
	carry->Want( std::move( calls ) );
}

// Its picture at the mouse, until it can be seen in a view
void idEditor::DescribeCarried( idKit &ui ) {
	constexpr float SIZE = 64.0f; // units
	constexpr float BESIDE = 12.0f;

	const kitImage_t image = assets->PictureOf( carry->Asset() );
	if ( carry->IsGivenUp() || carry->IsOverSomething()
		|| image == KIT_NO_IMAGE ) {
		return;
	}
	const idKitItem item = ui.Open( kitRole_t::GROUP, "Carried" );
	item->layer = 1;
	item->flags |= KIT_FLOAT;
	item->floating = { .side = kitFloat_t::POINT,
		.point = { ui.Mouse().x + ui.Pixels( BESIDE ),
			ui.Mouse().y + ui.Pixels( BESIDE ) } };
	KitImage( ui, "", image,
		{ .width = KitFixed( SIZE ), .height = KitFixed( SIZE ) } );
}

bool idEditor::FollowCarry() {
	if ( !carry->Apply() ) {
		return false;
	}
	level->Follow( selection );
	if ( const auto error = carry->TakeError() ) {
		Fail( *error );
	} else {
		Say( carry->IsOverSomething() ? carry->Step() : "" );
	}
	return true;
}

void idEditor::FinishCarry() {
	if ( !carry ) {
		return;
	}
	const auto results = carry->Finish();
	const bool isThing = carry->Asset().type != previewType_t::MATERIAL;
	const auto error = carry->TakeError();
	const auto step = carry->Step();
	carry.reset();

	level->Follow( selection );
	if ( error ) {
		Fail( *error );
	} else if ( results ) {
		Say( step );
		if ( isThing ) {
			SelectNew( *results );
		}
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
	const auto face = level->Face( selection.Active() );
	const auto asset = face
		? std::optional( editorAsset_t{ previewType_t::MATERIAL,
			  level->Geometry().Material( face->surface.material ) } )
		: AssetOf( level->Map(), selection.Active() );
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

	const bool isViewUsed = IsChanging()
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
