// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <chrono>

#include "../edit/AssetPlacement.h"
#include "../edit/EditReferences.h"
#include "EditorAssets.h"

// in the order of previewType_t
static constexpr std::string_view NAMES[] = { "Materials", "Models", "Entities",
	"Particles" };
static constexpr std::string_view KINDS[] = { "material", "model", "entityDef",
	"particle" };

// so many have to begin with the same word to be a folder
constexpr int FEW = 3;

std::string_view EditorAsset_KindOf( previewType_t type ) {
	return KINDS[static_cast<size_t>( type )];
}

// units
constexpr float PICTURE = 96.0f;
constexpr float TILE_WIDTH = PICTURE + 12.0f;
constexpr float TILE_HEIGHT = PICTURE + 44.0f;

static bool Contains( const std::string &text, const std::string &wanted ) {
	return idStr::FindText( text.c_str(), wanted.c_str(), false ) != -1;
}

static idVec2 ToVector( const editTextureSize_t &size ) {
	return idVec2( size.width, size.height );
}

idEditorAssets::idEditorAssets(
	idEditSession &session, const idKitDevice &device )
	: decls( session.Documents() ),
	  files( session.Documents(), decls ),
	  pictures( device, [this]( const std::string &material ) {
		  return files.TextureSizeOf( material ).transform( ToVector );
	  } ) {}

/*
==============================================================================

    What there is

==============================================================================
*/

/*
================
FolderOf

Entities have none, but a word that many of them begin with: `monster_`
================
*/
static std::string FolderOf( const std::string &name ) {
	const size_t slash = name.rfind( '/' );
	return name.substr(
		0, ( slash != name.npos ? slash : name.find( '_' ) ) + 1 );
}

/*
================
idEditorAssets::Read

The names of a kind, when somebody looks at it for the first time
================
*/
void idEditorAssets::Read() {
	constexpr const char *WALLS = "textures/"; // what a brush is made of

	kind_t &kind = Kind();
	kind.isRead = true;
	if ( !ingredients ) {
		if ( const auto read = decls.Refresh(); !read ) {
			error = read.error().message;
			return;
		}
		ingredients.emplace( decls, files );
	}

	std::map<std::string, int> numIn;
	for ( std::string &name :
		EditAssets_Find( decls, EditorAsset_KindOf( type ) ) ) {
		asset_t asset = { .name = std::move( name ) };
		asset.label = Latin1ToUTF8( asset.name );
		asset.folder = FolderOf( asset.label );
		numIn[asset.folder]++;
		kind.assets.push_back( std::move( asset ) );
	}
	for ( asset_t &asset : kind.assets ) {
		if ( !asset.folder.ends_with( '/' ) && numIn[asset.folder] < FEW ) {
			asset.folder.clear();
		}
	}
	std::ranges::sort( kind.assets, []( const asset_t &a, const asset_t &b ) {
		return idStr::Icmp( a.name.c_str(), b.name.c_str() ) < 0;
	} );
	MakeFolders();
	if ( type == previewType_t::MATERIAL && numIn.contains( WALLS ) ) {
		GoToFolder( WALLS );
	}
}

/*
================
idEditorAssets::MakeFolders

With all above them. When it is known which are empty they go, all at once
================
*/
void idEditorAssets::MakeFolders() {
	kind_t    &kind = Kind();
	const bool isKnown = kind.numLooked == std::ssize( kind.assets );

	std::map<std::string, int> numIn;
	for ( const asset_t &asset : kind.assets ) {
		if ( !hasAll && isKnown && asset.state != state_t::WHOLE ) {
			continue;
		}
		const std::string &path = asset.folder;
		numIn[""]++;
		for ( size_t i = 0; i < path.size(); i++ ) {
			if ( path[i] == '/' || i == path.size() - 1 ) {
				numIn[path.substr( 0, i + 1 )]++;
			}
		}
	}

	kind.folders.clear();
	std::vector<int> depths;
	for ( const auto &[path, num] : numIn ) {
		const bool isWord = !path.empty() && !path.ends_with( '/' );
		if ( isWord && num < FEW ) {
			continue;
		}
		const std::string_view inside =
			std::string_view( path ).substr( 0, path.size() - !path.empty() );
		const auto name = inside.substr( inside.rfind( '/' ) + 1 );

		kind.folders.push_back( { .path = path,
			.label = path.empty() ? "All"
				: name.empty()    ? path
								  : std::string( name ),
			.num = num } );
		depths.push_back( path.empty()
				? 0
				: 1 + static_cast<int>( std::ranges::count( inside, '/' ) ) );
	}
	kind.outline = {};
	kind.outline.SetDepths( std::move( depths ) );
	for ( size_t i = 1; i < kind.folders.size(); i++ ) {
		kind.outline.SetOpen(
			static_cast<int>( i ), kind.open.contains( kind.folders[i].path ) );
	}
}

void idEditorAssets::GoToFolder( const std::string &path ) {
	kind_t    &kind = Kind();
	const auto found = std::ranges::find( kind.folders, path, &folder_t::path );
	if ( found == kind.folders.end() ) {
		kind.folder.clear();
		return;
	}

	const int index = static_cast<int>( found - kind.folders.begin() );
	kind.folder = path;
	kind.outline.Reveal( index );
	for ( int i = 1; i < index; i++ ) {
		if ( kind.outline.IsOpen( i ) ) {
			kind.open.insert( kind.folders[i].path );
		}
	}
	isFolderRevealed = true;
}

/*
================
idEditorAssets::Find

What fits to the folder and the search, from the start
================
*/
void idEditorAssets::Find() {
	const kind_t &kind = Kind();

	fitting.clear();
	shown.clear();
	numKnown = 0;
	for ( size_t i = 0; i < kind.assets.size(); i++ ) {
		const asset_t &asset = kind.assets[i];
		if ( asset.folder.starts_with( kind.folder )
			&& Contains( asset.label, search ) ) {
			fitting.push_back( static_cast<int>( i ) );
		}
	}
	LookFurther( 0.0 );
}

/*
================
idEditorAssets::Look

Whether all files are there. What has no class in the code of the game can't be
in a level: a damage, a weapon in a hand
================
*/
void idEditorAssets::Look( asset_t &asset ) {
	if ( asset.state != state_t::UNKNOWN ) {
		return;
	}
	bool isWhole = ingredients->Add(
		EditAsset_OfKind( EditorAsset_KindOf( type ), asset.name ) );

	if ( type == previewType_t::ENTITY && isWhole ) {
		const editDeclPlace_t *place = decls.Find( DECL_ENTITYDEF, asset.name );
		isWhole = place
			&& std::ranges::any_of( decls.Inherit( *place ).keys,
				[]( const editInheritedKey_t &key ) {
					return EditText_Equal( key.key, "spawnclass" );
				} );
	}
	asset.state = isWhole ? state_t::WHOLE : state_t::LACKING;
}

/*
================
idEditorAssets::LookFurther

First at what the grid waits for, then at the rest, for the folders. What is
known already costs no time. True if the window has something new
================
*/
bool idEditorAssets::LookFurther( double milliseconds ) {
	using clock_type = std::chrono::steady_clock;
	const auto end = clock_type::now()
		+ std::chrono::duration<double, std::milli>( milliseconds );
	const auto canLook = [&]( const asset_t &asset ) {
		return asset.state != state_t::UNKNOWN || clock_type::now() < end;
	};

	kind_t      &kind = Kind();
	const size_t before = numKnown;
	for ( ; numKnown < fitting.size(); numKnown++ ) {
		asset_t &asset = kind.assets[fitting[numKnown]];
		if ( !hasAll ) {
			if ( !canLook( asset ) ) {
				return numKnown != before;
			}
			Look( asset );
		}
		if ( hasAll || asset.state == state_t::WHOLE ) {
			shown.push_back( fitting[numKnown] );
		}
	}

	const int num = static_cast<int>( kind.assets.size() );
	if ( hasAll || kind.numLooked == num ) {
		return numKnown != before;
	}
	while ( kind.numLooked < num && canLook( kind.assets[kind.numLooked] ) ) {
		Look( kind.assets[kind.numLooked++] );
	}
	if ( kind.numLooked == num ) {
		MakeFolders();
		return true;
	}
	return numKnown != before;
}

bool idEditorAssets::HasWork() const {
	if ( !isShown || !error.empty() ) {
		return false;
	}
	return pictures.HasWork() || numKnown < fitting.size()
		|| ( !hasAll && Kind().numLooked < std::ssize( Kind().assets ) );
}

bool idEditorAssets::Work(
	double milliseconds, const idEditorPictures::setImage_t &set ) {
	if ( pictures.HasWork() ) {
		pictures.Draw( milliseconds, set );
		return true;
	}
	return LookFurther( milliseconds );
}

editorAsset_t idEditorAssets::AssetAt( int index ) const {
	return { type, Kind().assets[index].name };
}

bool idEditorAssets::Show( const editorAsset_t &asset ) {
	type = asset.type;
	kind_t &kind = Kind();
	if ( !kind.isRead ) {
		Read();
	}

	const editAsset_t wanted =
		EditAsset_OfKind( EditorAsset_KindOf( type ), asset.name );
	const auto found =
		std::ranges::find_if( kind.assets, [&]( const asset_t &known ) {
			return EditAsset_OfKind( EditorAsset_KindOf( type ), known.name )
				== wanted;
		} );
	if ( found == kind.assets.end() ) {
		Find();
		return false;
	}

	Look( *found );
	if ( found->state == state_t::LACKING && !hasAll ) {
		hasAll = true;
		MakeFolders();
	}
	search.clear();
	GoToFolder( found->folder );
	kind.chosen = static_cast<int>( found - kind.assets.begin() );
	revealed = kind.chosen;

	// all that come before it in its folder
	Find();
	while ( !std::ranges::contains( shown, kind.chosen ) ) {
		LookFurther( 1.0 );
	}
	return true;
}

/*
==============================================================================

    What an asset is like

==============================================================================
*/

bool idEditorAssets::NeedsBrushes( const editorAsset_t &asset ) const {
	return asset.type == previewType_t::ENTITY
		&& EditClass_NeedsBrushes( decls, asset.name );
}

std::optional<editorAsset_t> idEditorAssets::Chosen() const {
	const auto kind = kinds.find( type );
	return kind == kinds.end() || kind->second.chosen == -1
		? std::nullopt
		: std::optional( AssetAt( kind->second.chosen ) );
}

/*
================
idEditorAssets::BoundsOf

A class says how large its thing is in the game. That of a figure begins at its
feet, wherever the pose has them
================
*/
idBounds idEditorAssets::BoundsOf( const editorAsset_t &asset ) const {
	const idBounds nothing( vec3_origin );

	if ( asset.type == previewType_t::ENTITY ) {
		const editDeclPlace_t *place = decls.Find( DECL_ENTITYDEF, asset.name );
		if ( !place ) {
			return nothing;
		}
		idBounds bounds;
		int      numRead = 0;
		for ( const editInheritedKey_t &key : decls.Inherit( *place ).keys ) {
			for ( int i = 0; i < 2; i++ ) {
				const char *name = i == 0 ? "editor_mins" : "editor_maxs";
				if ( EditText_Equal( key.key, name ) ) {
					numRead += sscanf( key.value.c_str(), "%f %f %f",
						&bounds[i].x, &bounds[i].y, &bounds[i].z );
				}
			}
		}
		if ( numRead == 6 ) {
			return bounds;
		}
	}

	const idEditorPictures::picture_t *picture = pictures.Find( asset );
	return picture && !picture->facts.isBroken
			&& asset.type != previewType_t::PARTICLE
		? picture->facts.bounds
		: nothing;
}

kitImage_t idEditorAssets::PictureOf( const editorAsset_t &asset ) const {
	const idEditorPictures::picture_t *picture = pictures.Find( asset );
	return picture ? picture->image : KIT_NO_IMAGE;
}

/*
==============================================================================

    Describing

==============================================================================
*/

void idEditorAssets::DescribeHead( idKit &ui ) {
	const idKitItem row = ui.Row( { .width = KitGrow(),
		.gap = ui.Theme().gap,
		.align = kitAlign_t::CENTER } );

	int chosen = static_cast<int>( type );
	if ( KitChoice( ui, "Kind", chosen, NAMES ) ) {
		type = static_cast<previewType_t>( chosen );
		if ( !Kind().isRead ) {
			Read();
		}
		MakeFolders(); // by a switch that may have changed since
		Find();
	}
	if ( KitTextField( ui, "Search", search,
			 { .hint = "Name", .live = true, .leaves = true },
			 { .width = KitGrow(), .icon = kitIcon_t::SEARCH } ) ) {
		Find();
	}
	if ( KitToggle( ui, "Unusable", hasAll,
			 { .tip = "Also show those that lack a file, and entities that "
					  "can't be in a level" } ) ) {
		MakeFolders();
		Find();
	}
}

void idEditorAssets::DescribeFolders( idKit &ui ) {
	kind_t    &kind = Kind();
	const bool hasCounts = kind.numLooked == std::ssize( kind.assets );

	int reveal = -1;
	if ( std::exchange( isFolderRevealed, false ) ) {
		const auto chosen =
			std::ranges::find( kind.folders, kind.folder, &folder_t::path );
		if ( chosen != kind.folders.end() ) {
			reveal = kind.outline.RowOf(
				static_cast<int>( chosen - kind.folders.begin() ) );
		}
	}
	const kitListEvent_t event = KitList(
		ui, "Folders", kind.outline.NumRows(),
		[&]( int row, idKitItem &item ) {
			const int       index = kind.outline.ItemOf( row );
			const folder_t &folder = kind.folders[index];

			// others may take their place before the window is painted
			item->text = ui.Keep( folder.label );
			item->tip = ui.Keep( folder.path );
			item->depth = kind.outline.Depth( index );
			if ( index > 0 && kind.outline.HasChildren( index ) ) {
				item->Set( KIT_EXPANDABLE );
				item->Set( KIT_EXPANDED, kind.outline.IsOpen( index ) );
			}
			item->Set( KIT_SELECTED, folder.path == kind.folder );
			if ( hasAll || hasCounts ) {
				KitLabel( ui, ui.Keep( std::to_string( folder.num ) ),
					{ .tone = kitTone_t::MUTED } );
			}
		},
		{ .width = KitFixed( 170.0f ), .height = KitGrow() }, reveal );
	if ( event.type == kitListEvent_t::NONE ) {
		return;
	}

	const int         index = kind.outline.ItemOf( event.row );
	const std::string path = kind.folders[index].path;
	const bool        isToggled = event.type == kitListEvent_t::TOGGLE
		|| ( event.type == kitListEvent_t::OPEN && index > 0 );
	if ( isToggled ) {
		kind.outline.Toggle( index );
		if ( kind.outline.IsOpen( index ) ) {
			kind.open.insert( path );
		} else {
			kind.open.erase( path );
		}
	} else if ( kind.folder != path ) {
		kind.folder = path;
		Find();
	}
}

/*
================
idEditorAssets::DescribeTile

The whole name is for the tip, there is only room for the end of it
================
*/
void idEditorAssets::DescribeTile( idKit &ui, int index, idKitItem &item ) {
	const asset_t                     &asset = Kind().assets[index];
	const idEditorPictures::picture_t *picture =
		pictures.Want( AssetAt( index ) );

	item->label = asset.label;
	item->tip = asset.label;
	item->Set( KIT_SELECTED, index == Kind().chosen );
	item->layout.align = kitAlign_t::CENTER;
	item->layout.padding = KitEdges( 4.0f );

	const bool isThere =
		picture && picture->image != KIT_NO_IMAGE && !picture->facts.isBroken;
	KitImage( ui, "", isThere ? picture->image : KIT_NO_IMAGE,
		{ .width = KitFixed( PICTURE ), .height = KitFixed( PICTURE ) } );

	const idKitItem texts = ui.Column( { .width = KitGrow() } );
	const auto      line = [&]( std::string_view text, kitTone_t tone ) {
        const idKitItem row = ui.Row( { .height = KitFixed( 17.0f ) } );
        KitLabel( ui, text, { .width = KitGrow(), .tone = tone } );
	};
	const std::string_view name = asset.label;
	const size_t           slash = name.rfind( '/' );
	line( slash == name.npos ? name : name.substr( slash + 1 ),
		kitTone_t::NORMAL );
	line( picture ? ui.Keep( picture->note ) : "…", kitTone_t::MUTED );
}

std::optional<editorAssetEvent_t> idEditorAssets::DescribeGrid( idKit &ui ) {
	int reveal = -1;
	if ( revealed ) {
		const auto found = std::ranges::find( shown, *revealed );
		reveal = found == shown.end()
			? -1
			: static_cast<int>( found - shown.begin() );
		revealed.reset();
	}

	const idKitItem around =
		ui.Column( { .width = KitGrow(), .height = KitGrow() } );
	if ( shown.empty() && numKnown == fitting.size() ) {
		KitParagraph( ui,
			fitting.empty()
				? "Nothing has this in its name."
				: "All that would be here lack files, or can't be in a level.",
			{ .tone = kitTone_t::MUTED } );
		return std::nullopt;
	}

	int                  first = -1;
	int                  last = -1;
	const kitListEvent_t event = KitGrid(
		ui, "Assets", static_cast<int>( shown.size() ),
		{ TILE_WIDTH, TILE_HEIGHT },
		[&]( int tile, idKitItem &item ) {
			DescribeTile( ui, shown[tile], item );
			first = first == -1 ? tile : first;
			last = tile;
		},
		{ .width = KitGrow(), .height = KitGrow() }, reveal );

	// those that come into view next
	const int end = std::min(
		last + ( last - first ) + 1, static_cast<int>( shown.size() ) );
	for ( int tile = last + 1; tile < end; tile++ ) {
		pictures.Want( AssetAt( shown[tile] ) );
	}

	const auto tell = [&]( editorAssetEvent_t::type_t what ) {
		return editorAssetEvent_t{ what, AssetAt( shown[event.row] ),
			event.modifiers };
	};
	switch ( event.type ) {
		case kitListEvent_t::CHOOSE:
			Kind().chosen = shown[event.row];
			return tell( editorAssetEvent_t::CHOOSE );
		case kitListEvent_t::OPEN: return tell( editorAssetEvent_t::USE );
		case kitListEvent_t::DRAG: return tell( editorAssetEvent_t::DRAG );
		case kitListEvent_t::DROP: return tell( editorAssetEvent_t::DROP );
		default: return std::nullopt;
	}
}

// All of its name, and what to do with it
std::optional<editorAssetEvent_t> idEditorAssets::DescribeChosen(
	idKit &ui, const useOf_t &useOf ) {
	const kind_t   &kind = Kind();
	const idKitItem row = ui.Row( { .width = KitGrow(),
		.height = KitFixed( ui.Theme().rowHeight ),
		.gap = ui.Theme().padding,
		.align = kitAlign_t::CENTER } );

	if ( kind.chosen == -1 ) {
		const std::string count = std::to_string( shown.size() )
			+ ( numKnown < fitting.size() ? " so far" : "" );
		KitLabel( ui, ui.Keep( count ),
			{ .key = "Count", .tone = kitTone_t::MUTED } );
		return std::nullopt;
	}

	const editorAsset_t asset = AssetAt( kind.chosen );
	KitLabel( ui, kind.assets[kind.chosen].label, { .key = "Chosen" } );
	if ( const auto *picture = pictures.Find( asset ) ) {
		KitLabel( ui, ui.Keep( picture->note ),
			{ .key = "Note", .tone = kitTone_t::MUTED } );
	}
	KitSpacer( ui );

	const use_t use = useOf( asset );
	if ( !use.label.empty()
		&& KitButton(
			ui, use.label, { .tip = use.tip, .disabled = !use.isPossible } ) ) {
		return { { editorAssetEvent_t::USE, asset } };
	}
	return std::nullopt;
}

std::optional<editorAssetEvent_t> idEditorAssets::Describe(
	idKit &ui, const useOf_t &useOf ) {
	constexpr float WIDE_ENOUGH = 460.0f; // for folders beside the grid

	const kitTheme_t &theme = ui.Theme();
	const idKitItem   page = ui.Column( { .width = KitGrow(),
		  .height = KitGrow(),
		  .padding = KitEdges( theme.gap ),
		  .gap = theme.gap } );
	page->look = kitLook_t::PANEL;

	isShown = true;
	if ( !Kind().isRead ) {
		Read();
		Find();
	}
	if ( !error.empty() ) {
		KitParagraph( ui, error, { .tone = kitTone_t::BAD } );
		return std::nullopt;
	}
	DescribeHead( ui );

	std::optional<editorAssetEvent_t> event;
	{
		const idKitItem  middle = ui.Row( { .width = KitGrow(),
			 .height = KitGrow(),
			 .gap = theme.gap,
			 .align = kitAlign_t::STRETCH } );
		const kitNode_t *last = ui.Last( page.Id() );
		if ( !last || last->rect.w >= ui.Pixels( WIDE_ENOUGH ) ) {
			DescribeFolders( ui );
		}
		event = DescribeGrid( ui );
	}
	const auto pressed = DescribeChosen( ui, useOf );
	return pressed ? pressed : event;
}
