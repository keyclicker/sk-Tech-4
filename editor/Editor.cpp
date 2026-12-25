// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../host/webgpu/HostDevice.h"
#include "Editor.h"

static constexpr std::string_view CONTENTS[] = { "Camera", "Top", "Front",
	"Side", "Outliner", "Inspector" };
static_assert( std::size( CONTENTS ) == idEditor::NUM_CONTENTS );

static constexpr std::string_view LAYOUT =
	"x0.18(4,x0.76(y0.62(0,x0.5(1,2)),5))";

static constexpr std::string_view SHADINGS[] = { "Lit", "Even", "Wire" };

idEditor::idEditor(
	const idKitDevice &device, editSettings_t settings, bool isVerbose )
	: device( device ),
	  engine( isVerbose ),
	  session( table, engine, std::move( settings ) ),
	  inspector( session,
		  [this](
			  const std::string &step, const std::vector<editCall_t> &calls ) {
			  soon.emplace_back( [=, this] { Do( step, calls ); } );
		  } ) {
	HostDevice_Share( device );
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
		selection.Clear();
		inspector.ForgetClasses();
		Say( "Opened " + map );
	} );
}

/*
==============================================================================

    Changing and selecting

==============================================================================
*/

bool idEditor::Do(
	const std::string &step, const std::vector<editCall_t> &calls ) {
	const editAnswer_t answer = session.RunAll( step, calls );
	if ( !answer.result ) {
		Fail( answer.result.error() );
		return false;
	}
	Say( step );
	return true;
}

void idEditor::Undo( bool isRedo ) {
	idEditHistory &history = session.History();
	const auto     find = [&]() -> std::string {
        std::string name;
        for ( const editStep_t &step : history.Steps() ) {
            if ( step.undone ) {
                return isRedo ? step.name : name;
            }
            name = step.name;
        }
        return isRedo ? "" : name;
	};
	const std::string name = find();

	const editResult_t<void> done = isRedo ? history.Redo() : history.Undo();
	if ( !done ) {
		Fail( done.error() );
		return;
	}
	Say( ( isRedo ? "Again: " : "Undone: " ) + name );
}

void idEditor::Save() {
	const editAnswer_t answer = session.Save();
	if ( !answer.result ) {
		Fail( answer.result.error() );
		return;
	}
	Say( answer.result->Find( "files" )->GetArray().empty()
			? "There is nothing to save"
			: "Saved " + level->Path() );
}

void idEditor::Select( std::vector<editorItem_t> items ) {
	soon.emplace_back(
		[this, items = std::move( items )] { selection.Set( items ); } );
}

void idEditor::LookAtSelection() {
	constexpr float SMALLEST = 64.0f; // or a lamp fills the view

	idBounds bounds = level->Bounds( selection );
	if ( bounds.IsCleared() ) {
		return;
	}
	bounds.AddBounds( idBounds( bounds.GetCenter() ).Expand( SMALLEST ) );

	for ( auto &[area, viewport] : viewports ) {
		viewport.camera.Frame( bounds );
	}
}

void idEditor::DescribeOutliner( idKit &ui ) {
	const auto choice = outliner.Describe( ui, *level, selection );
	if ( !choice ) {
		return;
	}
	Select( choice->items );
	if ( choice->isAimed ) {
		soon.emplace_back( [this] { LookAtSelection(); } );
	}
}

void idEditor::DescribeInspector( idKit &ui ) {
	if ( const auto item = inspector.Describe( ui, *level, selection ) ) {
		Select( { *item } );
	}
}

/*
================
idEditor::Point

The left button in a viewport. A click selects, and again at the same place
what is behind. A drag selects what is in a rectangle
================
*/
void idEditor::Point(
	idKit &ui, idKitAreas::area_t area, const kitSignal_t &signal ) {
	constexpr float SAME_PLACE = 3.0f;

	const idEditorViewport      &viewport = viewports.at( area );
	const idEditorLevel::sight_t sight = { viewport.camera,
		viewport.shading == editorShading_t::WIRE, hasMarks };
	const bool isMore = signal.modifiers & ( KIT_SHIFT | KIT_CTRL );

	if ( signal.dragged ) {
		box = { area, signal.mouse - signal.drag, signal.mouse };
	}
	if ( !signal.released ) {
		return;
	}

	idEditorSelection wanted;
	if ( box.area == area ) {
		box.area = -1;
		const kitRect_t rect = { std::min( box.from.x, box.to.x ),
			std::min( box.from.y, box.to.y ), std::abs( box.to.x - box.from.x ),
			std::abs( box.to.y - box.from.y ) };
		if ( isMore ) {
			wanted = selection;
		}
		wanted.Add( level->PickInside( sight, rect ) );
		Select( wanted.Items() );
		ui.Invalidate();
		return;
	}

	const std::vector<editorItem_t> hits = level->Pick( sight, signal.mouse );
	const bool isAgain = ( signal.mouse - lastClick ).Length() <= SAME_PLACE;
	lastClick = signal.mouse;

	if ( hits.empty() ) {
		if ( !isMore ) {
			Select( {} );
		}
		return;
	}
	if ( isMore ) {
		wanted = selection;
		wanted.Toggle( hits.front() );
		Select( wanted.Items() );
		return;
	}

	size_t next = 0;
	if ( isAgain && selection.Num() == 1 ) {
		const auto now = std::ranges::find( hits, selection.Active() );
		if ( now != hits.end() ) {
			next = ( now - hits.begin() + 1 ) % hits.size();
		}
	}
	Select( { hits[next] } );
}

void idEditor::DescribeBox( idKit &ui, const kitRect_t &rect ) const {
	const idKitItem item = ui.Open( kitRole_t::GROUP, "", "box" );
	item->look = kitLook_t::PREVIEW;
	item->layer = 1;
	item->flags |= KIT_FLOAT;
	item->floating = { .side = kitFloat_t::POINT,
		.point = { rect.x + std::min( box.from.x, box.to.x ),
			rect.y + std::min( box.from.y, box.to.y ) } };
	item->layout.width =
		KitFixed( std::abs( box.to.x - box.from.x ) / ui.Scale() );
	item->layout.height =
		KitFixed( std::abs( box.to.y - box.from.y ) / ui.Scale() );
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
	const kitSignal_t signal = viewport.Describe( ui, *level );
	if ( !viewport.IsSteering() && signal.button == kitButton_t::LEFT ) {
		Point( ui, area, signal );
	}
	if ( box.area == area ) {
		if ( const kitNode_t *last = ui.Last( viewport.Node() ) ) {
			DescribeBox( ui, last->rect );
		}
	}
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
	switch ( content ) {
		case OUTLINER: DescribeOutliner( ui ); break;
		case INSPECTOR: DescribeInspector( ui ); break;
		default: DescribeViewport( ui, area ); break;
	}
}

void idEditor::DrawViewports(
	const idKit &ui, const std::function<void( picture_t )> &setImage ) {
	if ( !level || !level->IsOpen() ) {
		return;
	}
	overlay->Update( *level, selection, Theme() );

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
		if ( KitMenuItem( ui, "Save", { .shortcut = "Ctrl+S" },
				 { .disabled = !level || !level->IsOpen() } ) ) {
			soon.emplace_back( [this] { Save(); } );
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Quit", { .shortcut = "Ctrl+Q" } ) ) {
			quit = true;
		}
	}
	const bool isOpen = level && level->IsOpen();
	if ( const idKitMenu menu = KitMenu( ui, "Edit" ); menu ) {
		const std::vector<editStep_t> &steps = session.History().Steps();
		const bool                     canUndo =
			std::ranges::contains( steps, false, &editStep_t::undone );
		const bool canRedo =
			std::ranges::contains( steps, true, &editStep_t::undone );
		if ( KitMenuItem( ui, "Undo", { .shortcut = "Ctrl+Z" },
				 { .disabled = !canUndo } ) ) {
			soon.emplace_back( [this] { Undo( false ); } );
		}
		if ( KitMenuItem( ui, "Redo", { .shortcut = "Ctrl+Shift+Z" },
				 { .disabled = !canRedo } ) ) {
			soon.emplace_back( [this] { Undo( true ); } );
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Select nothing", { .shortcut = "Esc" },
				 { .disabled = selection.IsEmpty() } ) ) {
			Select( {} );
		}
	}
	if ( const idKitMenu menu = KitMenu( ui, "View" ); menu ) {
		if ( KitMenuItem( ui, "Look at selection", { .shortcut = "F" },
				 { .disabled = selection.IsEmpty() } ) ) {
			LookAtSelection();
		}
		KitSeparator( ui );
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
	if ( isOpen ) {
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
	if ( level && level->IsOpen() ) {
		if ( ui.Shortcut( 'S', KIT_CTRL ) ) {
			soon.emplace_back( [this] { Save(); } );
		}
		if ( ui.Shortcut( 'Z', KIT_CTRL ) ) {
			soon.emplace_back( [this] { Undo( false ); } );
		}
		if ( ui.Shortcut( 'Z', KIT_CTRL | KIT_SHIFT )
			|| ui.Shortcut( 'Y', KIT_CTRL ) ) {
			soon.emplace_back( [this] { Undo( true ); } );
		}
		if ( ui.Shortcut( 'F' ) ) {
			LookAtSelection();
		}
		if ( ui.Shortcut( KIT_KEY_ESCAPE ) ) {
			Select( {} );
		}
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
	if ( !selection.IsEmpty() ) {
		KitLabel( ui, ui.Keep( va( "%d selected", selection.Num() ) ),
			{ .key = "Selected" } );
	}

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

	for ( const auto &function : std::exchange( soon, {} ) ) {
		function();
	}
	if ( level && level->IsOpen() ) {
		level->Follow( selection );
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

	if ( !soon.empty() ) {
		ui.Invalidate();
	}
}
