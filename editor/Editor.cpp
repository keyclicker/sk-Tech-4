// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "Editor.h"

static constexpr std::string_view CONTENTS[] = { "Camera", "Top", "Front",
	"Side" };
static_assert( std::size( CONTENTS ) == idEditor::NUM_CONTENTS );

static constexpr std::string_view LAYOUT = "y0.62(0,x0.5(1,2))";

static constexpr std::string_view SHADINGS[] = { "Lit", "Even", "Wire" };

idEditor::idEditor(
	const idKitDevice &device, editSettings_t settings, bool isVerbose )
	: device( device ),
	  engine( isVerbose ),
	  session( table, engine, std::move( settings ) ) {
	EditorDrawing_ShareDevice( device );
	ResetAreas();
}

/*
==============================================================================

    Work that takes its time

==============================================================================
*/

void idEditor::Later( std::string text, std::function<void()> function ) {
	workText = std::move( text );
	work = std::move( function );
	isWorkShown = false;
}

void idEditor::DoWork() {
	if ( isWorkShown ) {
		workText.clear();
		std::exchange( work, {} )();
	}
}

void idEditor::Fail( const editError_t &error ) {
	status = error.message;
	if ( !error.hint.empty() ) {
		status += ". " + error.hint;
	}
	hasFailed = true;
}

editResult_t<void> idEditor::StartEngine() {
	const auto variables = session.GetVariables();
	if ( !variables ) {
		return std::unexpected( variables.error() );
	}
	try {
		if ( const auto started = engine.Start( EDIT_NEEDS_DECLS, *variables );
			!started ) {
			return std::unexpected( started.error() );
		}
		drawing = std::make_unique<idEditorDrawing>( device );
		overlay = std::make_unique<idEditorOverlay>( device );
		level = std::make_unique<idEditorLevel>( session );
	} catch ( const idException &error ) {
		return std::unexpected(
			EditError_FromEngine( EDIT_ENGINE_BROKEN, error.error ) );
	}
	if ( !device.Error().empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_ENGINE_BROKEN,
			.message = "WebGPU: " + device.Error() } );
	}
	return {};
}

void idEditor::Start( std::string map ) {
	Later( "Starting the engine", [this, map = std::move( map )]() {
		if ( const editResult_t<void> started = StartEngine(); !started ) {
			Fail( started.error() );
			return;
		}
		if ( map.empty() ) {
			ChooseMap();
		} else {
			Open( map );
		}
	} );
}

void idEditor::Open( std::string map ) {
	// `game/a`, as the console of the game wants it, is enough
	if ( !map.starts_with( "maps/" ) ) {
		map = "maps/" + map;
	}
	if ( !map.ends_with( ".map" ) ) {
		map += ".map";
	}

	isChoosing = false;
	Later( "Opening " + map, [this, map]() {
		editResult_t<void> opened;
		try {
			opened = level->Open( map );
		} catch ( const idException &error ) {
			opened = std::unexpected(
				EditError_FromEngine( EDIT_ENGINE_ERROR, error.error ) );
		}
		if ( !opened ) {
			Fail( opened.error() );
			return;
		}
		viewports.clear();
		Say( "Opened " + map );
	} );
}

/*
==============================================================================

    The list of maps

==============================================================================
*/

void idEditor::FindMaps() {
	foundMaps.clear();
	for ( const std::string &map : maps ) {
		if ( map.contains( search ) ) {
			foundMaps.push_back( map );
		}
	}
}

void idEditor::ChooseMap() {
	maps.clear();
	idFileList *files = fileSystem->ListFilesTree( "maps", ".map", true );
	for ( int i = 0; i < files->GetNumFiles(); i++ ) {
		maps.emplace_back( files->GetFile( i ) );
	}
	fileSystem->FreeFileList( files );

	search.clear();
	FindMaps();
	isChoosing = true;
}

void idEditor::DescribeMaps( idKit &ui ) {
	const kitTheme_t &theme = ui.Theme();

	const idKitItem page = ui.Column( { .width = KitGrow(),
		.height = KitGrow(),
		.padding = KitEdges( 24.0f ),
		.gap = theme.padding } );
	page->look = kitLook_t::PANEL;
	KitHeading( ui, "Open a map" );
	{
		const idKitItem row =
			ui.Row( { .width = KitGrow(), .gap = theme.gap } );
		if ( KitTextField( ui, "Search", search,
				 { .hint = "Search by name", .live = true },
				 { .width = KitGrow(), .icon = kitIcon_t::SEARCH } ) ) {
			FindMaps();
		}
		if ( level->IsOpen()
			&& ( KitButton( ui, "Cancel" )
				|| ui.Shortcut( KIT_KEY_ESCAPE ) ) ) {
			isChoosing = false;
		}
	}
	if ( foundMaps.empty() ) {
		KitParagraph(
			ui, "No map has this in its name.", { .tone = kitTone_t::MUTED } );
		return;
	}

	const kitListEvent_t event = KitList( ui, "Maps",
		static_cast<int>( foundMaps.size() ), [&]( int row, idKitItem &item ) {
			item->text = ui.Keep( foundMaps[row] );
			item->Set( KIT_SELECTED, foundMaps[row] == level->Path() );
		} );
	if ( event.type == kitListEvent_t::OPEN
		|| ( event.type == kitListEvent_t::CHOOSE && !ui.HasFocusMoved() ) ) {
		Open( foundMaps[event.row] );
	}
}

/*
==============================================================================

    Viewports

==============================================================================
*/

void idEditor::ResetAreas() {
	areas = *idKitAreas::FromText( LAYOUT );
	viewports.clear();
}

idEditorViewport *idEditor::Viewport( editorViewKind_t kind ) {
	for ( auto &[area, viewport] : viewports ) {
		if ( viewport.camera.Kind() == kind ) {
			return &viewport;
		}
	}
	return nullptr;
}

bool idEditor::IsMoving() const {
	return isAnimated
		|| std::ranges::any_of( viewports,
			[]( const auto &entry ) { return entry.second.IsFlying(); } );
}

void idEditor::DescribeViewport( idKit &ui, idKitAreas::area_t area ) {
	const auto kind = static_cast<editorViewKind_t>( areas.Content( area ) );

	const auto [found, isNew] =
		viewports.try_emplace( area, device, area + 1, kind );
	idEditorViewport &viewport = found->second;
	if ( isNew ) {
		level->Enter( viewport.camera );
	}
	if ( viewport.camera.Kind() != kind ) {
		viewport.camera.SetKind( kind );
		viewport.shading = viewport.camera.IsFlat() ? editorShading_t::WIRE
													: editorShading_t::EVEN;
	}
	viewport.Describe( ui, *level );
}

void idEditor::DescribeArea(
	idKit &ui, idKitAreas::area_t area, idKitItem &item ) {
	int content = areas.Content( area );
	item->label = CONTENTS[content];

	{
		const idKitAreaHeader header( ui, areas, area );
		if ( KitDropdown( ui, "Shows", content, CONTENTS ) ) {
			areas.SetContent( area, content );
		}

		const auto viewport = viewports.find( area );
		if ( viewport != viewports.end()
			&& !viewport->second.camera.IsFlat() ) {
			int shading = static_cast<int>( viewport->second.shading );
			if ( KitChoice( ui, "Shading", shading, SHADINGS ) ) {
				viewport->second.shading =
					static_cast<editorShading_t>( shading );
			}
		}
	}
	DescribeViewport( ui, area );
}

void idEditor::DrawViewports(
	const idKit &ui, const std::function<void( picture_t )> &setImage ) {
	if ( !level || !level->IsOpen() ) {
		return;
	}
	level->Follow();
	overlay->Update( *level, Theme() );

	for ( auto &[area, viewport] : viewports ) {
		const int index = ui.Tree().Find( viewport.Node() );
		if ( index == KIT_NO_NODE || ui.Tree()[index].rect.IsEmpty() ) {
			continue;
		}
		const kitRect_t &rect = ui.Tree()[index].rect;
		viewport.Resize( std::max( 1, static_cast<int>( rect.w ) ),
			std::max( 1, static_cast<int>( rect.h ) ) );

		if ( viewport.Draw( *drawing,
				 { .level = *level,
					 .overlay = *overlay,
					 .grid = grid,
					 .theme = Theme(),
					 .scale = ui.Scale(),
					 .milliseconds = milliseconds,
					 .hasMarks = hasMarks } ) ) {
			setImage( { viewport.Image(), viewport.Picture() } );
		}
	}
}

/*
==============================================================================

    The window

==============================================================================
*/

void idEditor::DescribeMenus( idKit &ui ) {
	const idKitItem bar = KitMenuBar( ui );

	if ( const idKitMenu menu = KitMenu( ui, "File" ); menu ) {
		if ( KitMenuItem( ui, "Open…", { .shortcut = "Ctrl+O" },
				 { .disabled = !level } ) ) {
			ChooseMap();
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Quit", { .shortcut = "Ctrl+Q" } ) ) {
			quit = true;
		}
	}
	if ( const idKitMenu menu = KitMenu( ui, "View" ); menu ) {
		if ( KitMenuItem(
				 ui, "Grid", { .shortcut = "0", .checked = grid.isShown } ) ) {
			grid.isShown = !grid.isShown;
		}
		if ( KitMenuItem( ui, "Smaller grid", { .shortcut = "[" } ) ) {
			grid.SetSize( grid.size * 0.5f );
		}
		if ( KitMenuItem( ui, "Larger grid", { .shortcut = "]" } ) ) {
			grid.SetSize( grid.size * 2.0f );
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Lights and boxes", { .checked = hasMarks } ) ) {
			hasMarks = !hasMarks;
		}
		if ( KitMenuItem( ui, "Animate", { .checked = isAnimated } ) ) {
			isAnimated = !isAnimated;
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Light theme", { .checked = isLight } ) ) {
			isLight = !isLight;
		}
		if ( KitMenuItem( ui, "Reset areas" ) ) {
			ResetAreas();
		}
	}

	KitSpacer( ui );
	if ( level && level->IsOpen() ) {
		KitLabel( ui, ui.Keep( level->Path() ), { .tone = kitTone_t::MUTED } );
	}
}

void idEditor::DescribeKeys( idKit &ui ) {
	if ( ui.Shortcut( 'Q', KIT_CTRL ) ) {
		quit = true;
	}
	if ( level && ui.Shortcut( 'O', KIT_CTRL ) ) {
		ChooseMap();
	}

	// the letters steer it
	if ( IsMoving() && !isAnimated ) {
		return;
	}
	if ( ui.Shortcut( '[' ) ) {
		grid.SetSize( grid.size * 0.5f );
	}
	if ( ui.Shortcut( ']' ) ) {
		grid.SetSize( grid.size * 2.0f );
	}
	if ( ui.Shortcut( '0' ) ) {
		grid.isShown = !grid.isShown;
	}
}

void idEditor::DescribeStatus( idKit &ui ) {
	const idKitItem bar = ui.Row( { .width = KitGrow(),
		.height = KitFixed( ui.Theme().rowHeight ),
		.padding = KitEdges( ui.Theme().padding, 0.0f ),
		.gap = 16.0f } );
	bar->look = kitLook_t::HEADER;

	KitLabel( ui, ui.Keep( status ),
		{ .key = "Status",
			.tone = hasFailed ? kitTone_t::BAD : kitTone_t::NORMAL } );
	KitSpacer( ui );

	for ( const auto &[area, viewport] : viewports ) {
		if ( viewport.IsFlying() ) {
			KitLabel( ui,
				ui.Keep( va( "%.0f units a second", viewport.FlySpeed() ) ),
				{ .key = "Speed", .tone = kitTone_t::MUTED } );
		}
	}
	KitLabel( ui, ui.Keep( va( "Grid %g", grid.size ) ), { .key = "Grid" } );
}

void idEditor::DescribeMessage( idKit &ui, std::string_view text ) {
	const idKitItem page = ui.Column( { .width = KitGrow(),
		.height = KitGrow(),
		.align = kitAlign_t::CENTER,
		.justify = kitAlign_t::CENTER } );
	KitLabel( ui, text, { .tone = kitTone_t::MUTED } );
}

void idEditor::Describe( idKit &ui ) {
	if ( isAnimated ) {
		milliseconds = static_cast<int>( ui.Platform().Time() * 1000.0 );
	}

	const auto isDescribed = [&]( const auto &entry ) {
		const std::vector<idKitAreas::area_t> all = areas.All();
		return std::ranges::contains( all, entry.first );
	};
	std::erase_if(
		viewports, [&]( const auto &entry ) { return !isDescribed( entry ); } );

	DescribeKeys( ui );
	DescribeMenus( ui );

	if ( work ) {
		DescribeMessage( ui, workText );
		isWorkShown = true;
	} else if ( isChoosing ) {
		DescribeMaps( ui );
	} else if ( level && level->IsOpen() ) {
		const idKitItem middle = ui.Column( { .height = KitGrow() } );
		KitAreas( ui, areas, [&]( idKitAreas::area_t area, idKitItem &item ) {
			DescribeArea( ui, area, item );
		} );
	} else {
		DescribeMessage( ui, "Nothing is open" );
	}
	DescribeStatus( ui );
}
