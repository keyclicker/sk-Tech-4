// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../edit/EditMapQuery.h"
#include "../host/webgpu/HostDevice.h"
#include "Editor.h"

static constexpr std::string_view CONTENTS[] = { "Camera", "Top", "Front",
	"Side", "Outliner", "Inspector", "Problems", "History", "Assets" };
static_assert( std::size( CONTENTS ) == idEditor::NUM_CONTENTS );

static constexpr std::string_view LAYOUT =
	"x0.18(4,x0.74(y0.62(0,x0.5(1,2)),y0.7(5,6)))";

// what a wall is made of before somebody looks at it
static constexpr const char *DEFAULT_MATERIAL = "textures/common/caulk";

static bool IsMaterial( const char *name ) {
	return declManager->FindDeclWithoutParsing( DECL_MATERIAL, name, false )
		!= nullptr;
}

static constexpr std::string_view SHADINGS[] = { "Lit", "Even", "Wire" };

idEditor::idEditor(
	const idKitDevice &device, editSettings_t settings, bool isVerbose )
	: device( device ),
	  engine( isVerbose ),
	  session( table, engine, std::move( settings ) ),
	  inspector( session, StepMaker() ),
	  texture( session, StepMaker() ),
	  patch( StepMaker() ),
	  jobs( session.GetSettings().programs,
		  session.GetSettings().project / idEditProject::LOCAL_FOLDER ),
	  tool( session ) {
	HostDevice_Share( device );
	ResetAreas();
}

// for a part of the window that changes the level
editorDo_t idEditor::StepMaker() {
	return [this](
			   const std::string &step, const std::vector<editCall_t> &calls ) {
		soon.emplace_back( [=, this] { Do( step, calls ); } );
	};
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
		assets = std::make_unique<idEditorAssets>( session, device );
		recovery = std::make_unique<idEditRecovery>( session );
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
		OfferUnsaved();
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

	chooser.reset();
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
		tool.material =
			IsMaterial( DEFAULT_MATERIAL ) ? DEFAULT_MATERIAL : "_default";
		inspector.ForgetClasses();
		problems.Clear();
		overlay->SetLeak( {} );
		tool.WorkAt( level->Start(), false );
		isConflict = false;
		CheckLevel();
		Say( "Opened " + map );
	} );
}

/*
==============================================================================

    Selecting

==============================================================================
*/

void idEditor::DescribeOutliner( idKit &ui ) {
	const auto choice = outliner.Describe( ui, *level, selection );
	if ( !choice ) {
		return;
	}
	Select( choice->items );
	soon.emplace_back( [this, isAimed = choice->isAimed] {
		isAimed ? LookAtSelection() : ShowSelection();
	} );
}

void idEditor::DescribeInspector( idKit &ui ) {
	const auto chosen = std::ranges::contains( ShownContents(), int{ ASSETS } )
		? assets->Chosen()
		: std::nullopt;
	const auto offerOf =
		[&]( const std::string &key,
			const std::string  &type ) -> std::optional<std::string> {
		if ( !chosen ) {
			return std::nullopt;
		}
		const std::string_view kind = EditorAsset_KindOf( chosen->type );
		return ( type == kind ? std::optional( chosen->name )
							  : EditAsset_InKey( key, kind, chosen->name ) )
			.transform( Latin1ToUTF8 );
	};
	if ( const auto item = inspector.Describe(
			 ui, *level, selection, texture, patch, offerOf ) ) {
		Select( { *item } );
	}
}

/*
==============================================================================

    The tool

==============================================================================
*/

idEditorTool::view_t idEditor::ToolView(
	const idEditorViewport &viewport ) const {
	return { *level, selection, viewport.camera, grid, scale };
}

// Until it ends all keys are for the tool, and not for what had the keyboard
void idEditor::BeginByKey( idKit &ui, editorTool_t what ) {
	const auto found = viewports.find( lastArea );
	if ( found == viewports.end() || !found->second.Mouse() ) {
		Say( "Point at a view first" );
		return;
	}
	if ( selection.IsEmpty() ) {
		Say( "Select something first" );
		return;
	}
	ui.SetFocus( KIT_NO_ID );
	tool.Begin( ToolView( found->second ), what, *found->second.Mouse() );
	if ( !SayToolError() ) {
		Say( tool.Text() );
	}
}

void idEditor::FinishTool() {
	const std::string name = tool.Finish();
	level->Follow( selection );

	if ( const std::optional<idJson> made = tool.TakeMade() ) {
		if ( tool.kind != editorTool_t::CUT ) {
			selection.Clear();
		}
		SelectMore( *made );
	}
	if ( !name.empty() ) {
		Say( name );
	}
}

bool idEditor::PointTool( idKitAreas::area_t area, const kitSignal_t &signal ) {
	const idEditorTool::view_t view = ToolView( viewports.at( area ) );
	const bool                 isFree = signal.modifiers & KIT_CTRL;

	if ( signal.pressed ) {
		// the second half of a double click on what was here before
		isGivenUp = signal.clicks > 1 && pressedArea != area;
		isDragging = false;
		pressedArea = area;
	}

	if ( tool.IsByKey() ) {
		if ( signal.pressed ) {
			isGivenUp = true; // it is not the beginning of anything
			if ( signal.button == kitButton_t::LEFT ) {
				FinishTool();
			} else {
				tool.Cancel();
				Say( "Taken back" );
			}
		} else if ( area == lastArea && signal.hovered ) {
			tool.Drag( view, signal.mouse, isFree );
		}
		return true;
	}
	if ( !signal.held || signal.button != kitButton_t::LEFT ) {
		return false; // it may be busy in another view
	}

	if ( signal.pressed && !isGivenUp
		&& !( signal.modifiers & ( KIT_SHIFT | KIT_CTRL | KIT_ALT ) ) ) {
		tool.Press( view, signal.mouse );
		SayToolError();
	}
	if ( isGivenUp ) {
		return true;
	}
	if ( !tool.IsBusy() ) {
		return false;
	}

	isDragging |= signal.dragged;
	if ( isDragging ) {
		tool.Drag( view, signal.mouse, isFree );
	}
	if ( signal.released ) {
		if ( isDragging ) {
			FinishTool();
			return true;
		}
		tool.Cancel(); // a click, which selects
		return false;
	}
	return true;
}

bool idEditor::SayToolError() {
	const std::string error = tool.TakeError();
	if ( error.empty() ) {
		return false;
	}
	status = error;
	hasFailed = true;
	return true;
}

bool idEditor::FollowTool() {
	if ( carry ) {
		return FollowCarry();
	}
	if ( !tool.IsBusy() || !tool.Apply() ) {
		return false;
	}
	level->Follow( selection );
	if ( !SayToolError() ) {
		Say( tool.Text() );
	}
	return true;
}

bool idEditor::HasFacesIn( const idEditorViewport &viewport ) const {
	return tool.kind == editorTool_t::FACE && !viewport.camera.IsFlat();
}

std::vector<editorItem_t> idEditor::HitsAt(
	const idEditorViewport &viewport, kitVec_t pixel ) const {
	if ( HasFacesIn( viewport ) ) {
		return level->PickFaces( viewport.camera.RayAt( pixel ) );
	}
	return level->Pick(
		{ viewport.camera, viewport.shading == editorShading_t::WIRE,
			hasMarks },
		pixel );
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
		if ( tool.kind == editorTool_t::POINT && !tool.points.IsEmpty() ) {
			tool.points.Choose(
				tool.points.Inside( viewport.camera, rect ), isMore );
			ui.Invalidate();
			return;
		}
		wanted.Add( level->PickInside( sight, rect ) );
		Select( wanted.Items() );
		ui.Invalidate();
		return;
	}

	if ( tool.kind == editorTool_t::POINT ) {
		const std::vector<idVec3> hit =
			tool.points.Hit( viewport.camera, signal.mouse, scale );
		if ( !hit.empty() ) {
			isMore ? tool.points.Toggle( hit )
				   : tool.points.Choose( hit, false );
			return;
		}
	}

	if ( HasFacesIn( viewport ) && ( signal.modifiers & KIT_CTRL ) ) {
		AlignToFace( viewport, signal.mouse );
		return;
	}

	const std::vector<editorItem_t> hits = HitsAt( viewport, signal.mouse );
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

// A menu is for what is under it. Beside of everything it is for the selection
void idEditor::PointMenu( const idEditorViewport &viewport, kitVec_t pixel ) {
	if ( idEditorTool::IsOnSelection( ToolView( viewport ), pixel ) ) {
		return;
	}
	const std::vector<editorItem_t> hits = HitsAt( viewport, pixel );
	if ( !hits.empty() ) {
		Select( { hits.front() } );
	}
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

    A list to choose from, maps or classes

==============================================================================
*/

void idEditor::chooser_t::Find() {
	found.clear();
	for ( const std::string &name : names ) {
		if ( idStr::FindText( name.c_str(), search.c_str(), false ) != -1 ) {
			found.push_back( name );
		}
	}
}

std::string idEditor::MapPath() const {
	return level && level->IsOpen() ? level->Path() : "";
}

void idEditor::ChooseMap() {
	chooser.emplace();
	chooser->title = "Open a map";
	chooser->now = level->IsOpen() ? level->Path() : "";
	chooser->choose = [this]( const std::string &map ) { Open( map ); };

	idFileList *files = fileSystem->ListFilesTree( "maps", ".map", true );
	for ( int i = 0; i < files->GetNumFiles(); i++ ) {
		chooser->names.emplace_back( files->GetFile( i ) );
	}
	fileSystem->FreeFileList( files );
	chooser->Find();
}

void idEditor::ChooseClass(
	std::string title, std::function<void( const std::string & )> choose ) {
	chooser.emplace();
	chooser->title = std::move( title );
	chooser->choose = [this, choose = std::move( choose )](
						  const std::string &name ) {
		chooser.reset();
		choose( name );
	};

	for ( int i = 0; i < declManager->GetNumDecls( DECL_ENTITYDEF ); i++ ) {
		chooser->names.push_back( Latin1ToUTF8(
			declManager->DeclByIndex( DECL_ENTITYDEF, i, false )->GetName() ) );
	}
	std::ranges::sort( chooser->names );
	chooser->Find();
}

void idEditor::DescribeChooser( idKit &ui ) {
	const kitTheme_t &theme = ui.Theme();

	const idKitItem page = ui.Column( { .width = KitGrow(),
		.height = KitGrow(),
		.padding = KitEdges( 24.0f ),
		.gap = theme.padding } );
	page->look = kitLook_t::PANEL;
	KitHeading( ui, chooser->title );

	const idKitItem middle =
		ui.Column( { .width = KitFixed( 560.0f ), .height = KitGrow() } );

	// Enter in the field is for the first that was found
	const std::vector<std::string> &found = chooser->found;
	const kitNode_t                *focus = ui.Last( ui.Focus() );
	std::optional<int>              chosen;
	if ( focus && focus->role == kitRole_t::TEXT_FIELD && !found.empty()
		&& ui.TakeKey( KIT_KEY_ENTER ) ) {
		chosen = 0;
	}
	{
		const idKitItem row =
			ui.Row( { .width = KitGrow(), .gap = theme.gap } );
		if ( KitTextField( ui, "Search", chooser->search,
				 { .hint = "Search by name", .live = true, .begins = true },
				 { .width = KitGrow(), .icon = kitIcon_t::SEARCH } ) ) {
			chooser->Find();
		}
		if ( level->IsOpen()
			&& ( KitButton( ui, "Cancel" )
				|| ui.Shortcut( KIT_KEY_ESCAPE ) ) ) {
			soon.emplace_back( [this] { chooser.reset(); } );
		}
	}
	if ( found.empty() ) {
		KitParagraph(
			ui, "Nothing has this in its name.", { .tone = kitTone_t::MUTED } );
		return;
	}

	const kitListEvent_t event = KitList( ui, "Names",
		static_cast<int>( found.size() ), [&]( int row, idKitItem &item ) {
			item->text = ui.Keep( found[row] );
			item->Set( KIT_SELECTED, found[row] == chooser->now );
		} );
	if ( event.type == kitListEvent_t::OPEN
		|| ( event.type == kitListEvent_t::CHOOSE && !ui.HasFocusMoved() ) ) {
		chosen = event.row;
	}
	if ( chosen ) {
		soon.emplace_back( [choose = chooser->choose, name = found[*chosen]] {
			choose( name );
		} );
	}
}

/*
==============================================================================

    Viewports

==============================================================================
*/

void idEditor::ResetAreas() {
	areas = *idKitAreas::FromText( LAYOUT );
	behindAssets.reset();
	viewports.clear();
}

// What lies under the inspector makes place, if nothing shows it already
void idEditor::ShowContent( content_t content ) {
	const std::vector<idKitAreas::area_t> all = areas.All();
	const auto                            shows = [&]( int wanted ) {
        return std::ranges::find( all, wanted,
									   [&]( idKitAreas::area_t area ) { return areas.Content( area ); } );
	};

	if ( shows( content ) != all.end() ) {
		return;
	}
	for ( const content_t least : { PROBLEMS, HISTORY, INSPECTOR, SIDE } ) {
		if ( const auto found = shows( least ); found != all.end() ) {
			areas.SetContent( *found, content );
			return;
		}
	}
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
	const kitSignal_t signal =
		viewport.Describe( ui, *level, [&]( idKitItem &item ) {
			const auto menu = KitContextMenu( ui, item, "Here" );
			if ( menu ) {
				DescribeSelectionMenu( ui );
				KitSeparator( ui );
				DescribeAddMenu( ui );
			} else if ( lastArea == area ) {
				menuPlace.reset();
			}
		} );
	if ( signal.held || ( signal.hovered && !tool.IsBusy() ) ) {
		lastArea = area;
	}

	// the right button turns the camera, or opens a menu if it did not
	if ( signal.released && signal.button == kitButton_t::RIGHT
		&& !signal.dragged && !isGivenUp ) {
		menuPlace = PlaceIn( viewport, signal.mouse, SnapStep() );
		PointMenu( viewport, signal.mouse );
		ui.OpenPopup( viewport.Node(), ui.Mouse() );
	}
	if ( !PointTool( area, signal ) && !viewport.IsSteering()
		&& signal.button == kitButton_t::LEFT ) {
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
		case PROBLEMS: DescribeProblems( ui ); break;
		case HISTORY: DescribeHistory( ui ); break;
		case ASSETS: DescribeAssets( ui ); break;
		default: DescribeViewport( ui, area ); break;
	}
}

void idEditor::DrawViewports(
	const idKit &ui, const std::function<void( picture_t )> &setImage ) {
	if ( !level || !level->IsOpen() ) {
		return;
	}
	overlay->Update( *level, selection, Theme() );
	tool.Follow( *level, selection );

	for ( auto &[area, viewport] : viewports ) {
		const int index = ui.Tree().Find( viewport.Node() );
		if ( index == KIT_NO_NODE || ui.Tree()[index].rect.IsEmpty() ) {
			continue;
		}
		const kitRect_t &rect = ui.Tree()[index].rect;
		viewport.Resize( std::max( 1, static_cast<int>( rect.w ) ),
			std::max( 1, static_cast<int>( rect.h ) ) );

		idEditorLines handles;
		tool.AddLines( ToolView( viewport ), viewport.Mouse(), handles );
		if ( viewport.Draw( *drawing,
				 { .level = *level,
					 .overlay = *overlay,
					 .grid = grid,
					 .tool = handles,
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
			soon.emplace_back( [this] { Quit(); } );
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
		DescribeSelectionMenu( ui );
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Select nothing", { .shortcut = "Esc" },
				 { .disabled = selection.IsEmpty() } ) ) {
			Select( {} );
		}
		if ( KitMenuItem( ui, "History" ) ) {
			ShowContent( HISTORY );
		}
	}
	if ( const idKitMenu menu = KitMenu( ui, "Add", { .disabled = !isOpen } );
		menu ) {
		DescribeAddMenu( ui );
	}
	if ( const idKitMenu menu = KitMenu( ui, "View" ); menu ) {
		if ( KitMenuItem( ui, "Look at selection", { .shortcut = "F" },
				 { .disabled = selection.IsEmpty() } ) ) {
			LookAtSelection();
		}
		if ( KitMenuItem( ui, "Assets", { .shortcut = "B" },
				 { .disabled = !isOpen } ) ) {
			ToggleAssets();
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
		if ( KitMenuItem(
				 ui, "Snap to the grid", { .checked = grid.isSnapping } ) ) {
			grid.isSnapping = !grid.isSnapping;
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

	if ( const idKitMenu menu = KitMenu( ui, "Level", { .disabled = !isOpen } );
		menu ) {
		const auto add = [&]( std::string_view label, std::string_view shortcut,
							 std::function<void()> function ) {
			if ( KitMenuItem( ui, label, { .shortcut = shortcut },
					 { .disabled = jobs.IsRunning() } ) ) {
				soon.push_back( std::move( function ) );
			}
		};
		add( "Save and compile", "F7", [this] { Compile( false ); } );
		add( "Save and play", "F5", [this] { RunGame(); } );
		add( "Save, compile and play", "Ctrl+F5", [this] { Compile( true ); } );
	}

	if ( const idKitMenu menu = KitMenu( ui, "Help" ); menu ) {
		if ( KitMenuItem( ui, "Keys", { .shortcut = "F1" } ) ) {
			isShowingKeys = true;
		}
	}

	KitSpacer( ui );
	if ( isOpen ) {
		const std::string name = level->Path() + ( hasUnsaved ? " *" : "" );
		KitLabel( ui, ui.Keep( name ),
			{ .key = "Map",
				.tip = hasUnsaved ? "It has changes that are not saved" : "",
				.tone = kitTone_t::MUTED } );
	}
}

// the next brush is made of what the last one was, and is as deep
void idEditor::FollowSelection() {
	if ( followedSelection == selection.Revision() ) {
		return;
	}
	followedSelection = selection.Revision();
	if ( selection.IsEmpty() ) {
		return;
	}
	const editorItem_t &active = selection.Active();
	if ( const auto face = level->Face( active ) ) {
		tool.material = Latin1ToUTF8(
			level->Geometry().Material( face->surface.material ) );
		return;
	}
	tool.WorkAt( level->Bounds( selection ), active.IsPrimitive() );
	if ( !active.IsPrimitive() ) {
		return;
	}
	const std::vector<std::string> materials =
		EditMap_Materials( level->Map(), 0, active.primitive );
	if ( !materials.empty() ) {
		tool.material = Latin1ToUTF8( materials[0] );
	}
}

/*
================
idEditor::DescribeSelectionMenu

In the menu of the window, and at the mouse in a viewport
================
*/
void idEditor::DescribeSelectionMenu( idKit &ui ) {
	if ( selection.HasFaces() ) {
		DescribeFaceMenu( ui );
		return;
	}
	const bool hasEntities = !selection.Entities().empty();
	const bool hasBrushes = !selection.Primitives().empty();

	const auto add = [&]( std::string_view label, std::string_view shortcut,
						 bool isPossible, std::function<void()> function ) {
		if ( KitMenuItem( ui, label, { .shortcut = shortcut },
				 { .disabled = !isPossible } ) ) {
			soon.push_back( std::move( function ) );
		}
	};
	add( "Duplicate", "Shift+D", hasEntities || hasBrushes,
		[this] { Duplicate(); } );
	add( "Delete", "Del", hasEntities || hasBrushes, [this] { Delete(); } );
	add( "Make a room of it", "", hasBrushes && !hasEntities,
		[this] { MakeRoom(); } );
	add( "Make an entity of it…", "", hasBrushes, [this] {
		ChooseClass( "What is it to be?",
			[this]( const std::string &name ) { MakeEntity( name ); } );
	} );
	add( "Give brushes to the world", "", hasEntities,
		[this] { GiveToWorld(); } );
	add( "Show in assets", "Shift+B", hasEntities || hasBrushes,
		[this] { ShowInAssets(); } );
	add( "Select its faces", "", hasEntities || hasBrushes,
		[this] { SelectFaces( true ); } );
}

void idEditor::DescribeAddMenu( idKit &ui ) {
	const auto add = [&]( std::string_view label, const char *className ) {
		if ( KitMenuItem( ui, label ) ) {
			soon.emplace_back( [=, this] { AddEntity( className ); } );
		}
	};
	if ( KitMenuItem( ui, "Brush", { .shortcut = "4" } ) ) {
		tool.kind = editorTool_t::BRUSH;
		tool.shape = editorForm_t::BOX;
	}
	if ( KitMenuItem( ui, "Patch" ) ) {
		tool.kind = editorTool_t::BRUSH;
		tool.shape = editorForm_t::CYLINDER;
	}
	add( "Light", "light" );
	add( "Player start", "info_player_start" );
	if ( KitMenuItem( ui, "Entity…" ) ) {
		soon.emplace_back( [this, place = menuPlace] {
			ChooseClass(
				"Add an entity", [this, place]( const std::string &name ) {
					menuPlace = place;
					AddEntity( name );
					menuPlace.reset();
				} );
		} );
	}
}

/*
================
idEditor::DescribeTools
================
*/
void idEditor::DescribeTools( idKit &ui ) {
	static constexpr std::string_view NAMES[] = { "Move", "Rotate", "Size",
		"Brush", "Faces", "Points", "Cut" };
	static_assert(
		std::size( NAMES ) == static_cast<size_t>( editorTool_t::COUNT ) );

	const idKitItem bar = ui.Row( { .width = KitGrow(),
		.height = KitFixed( ui.Theme().headerHeight ),
		.padding = KitEdges( ui.Theme().padding, 0.0f ),
		.gap = ui.Theme().padding,
		.align = kitAlign_t::CENTER } );
	bar->look = kitLook_t::HEADER;

	int kind = static_cast<int>( tool.kind );
	if ( KitChoice( ui, "Tool", kind, NAMES,
			 { .tip = "What the left button does. 1 to 7" } ) ) {
		tool.kind = static_cast<editorTool_t>( kind );
	}
	if ( tool.kind == editorTool_t::CUT ) {
		static constexpr std::string_view PARTS[] = { "Both", "Left", "Right" };

		int keep = static_cast<int>( tool.keep );
		if ( KitChoice( ui, "Keep", keep, PARTS,
				 { .tip = "Which parts of the brush stay, seen along the line "
						  "from where you begin it" } ) ) {
			tool.keep = static_cast<editorKeep_t>( keep );
		}
	}
	if ( tool.kind == editorTool_t::BRUSH ) {
		static constexpr std::string_view SHAPES[] = { "Box", "Flat", "Bevel",
			"End cap", "Cylinder" };

		int shape = static_cast<int>( tool.shape );
		if ( KitDropdown( ui, "Shape", shape, SHAPES,
				 { .tip = "What is drawn: a brush, or a patch in a box of that "
						  "size, along the view. Where you begin is inside of "
						  "a bevel and the open end of an end cap" } ) ) {
			tool.shape = static_cast<editorForm_t>( shape );
		}
	}
	KitToggle( ui, "Snap", grid.isSnapping,
		{ .tip = "To the lines of the grid, and to 15 degrees. Ctrl while "
				 "dragging does the opposite" } );

	KitTextField( ui, "Material", tool.material,
		{ .hint = "material", .leaves = true },
		{ .tip = "Of the next brush. Selecting one takes its material",
			.width = KitFixed( 260.0f ) } );
	if ( KitButton( ui, "Paint",
			 { .tip = "Give the material to the brushes or faces that are "
					  "selected",
				 .disabled = texture.IsEmpty() } ) ) {
		soon.emplace_back( [this] { SetMaterial( tool.material ); } );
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
	DescribeJob( ui );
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

	scale = ui.Scale();
	if ( assets ) {
		assets->Begin();
	}
	for ( const auto &function : std::exchange( soon, {} ) ) {
		function();
	}
	if ( level && level->IsOpen() ) {
		level->Follow( selection );
		FollowSelection();
		texture.Follow( *level, selection );
		patch.Follow( *level, selection );
		tool.Follow( *level, selection );
		FollowUnsaved();
	}

	const auto isDescribed = [&]( const auto &entry ) {
		const std::vector<idKitAreas::area_t> all = areas.All();
		return behindAssets // some may come back
			|| ( std::ranges::contains( all, entry.first )
				&& areas.Content( entry.first ) <= SIDE );
	};
	std::erase_if(
		viewports, [&]( const auto &entry ) { return !isDescribed( entry ); } );

	isCarried = false;
	if ( question || isShowingKeys || chooser || ui.HasPopup() ) {
		pressedArea = -1; // the next press in a view is not a second one
	}
	DescribeKeys( ui );
	DescribeMenus( ui );

	if ( work ) {
		DescribeMessage( ui, workText );
		isWorkShown = true;
	} else if ( question ) {
		DescribeQuestion( ui );
	} else if ( isShowingKeys ) {
		DescribeKeyList( ui );
	} else if ( chooser ) {
		DescribeChooser( ui );
	} else if ( level && level->IsOpen() ) {
		DescribeTools( ui );
		if ( isConflict ) {
			DescribeConflict( ui );
		}
		const idKitItem middle = ui.Column( { .height = KitGrow() } );
		KitAreas( ui, areas, [&]( idKitAreas::area_t area, idKitItem &item ) {
			DescribeArea( ui, area, item );
		} );
	} else {
		DescribeMessage( ui, "Nothing is open" );
	}
	DescribeStatus( ui );
	if ( carry && !isCarried ) { // where it came from is gone
		carry->GiveUp();
		carry.reset();
		ui.Invalidate();
	}

	if ( !soon.empty() ) {
		ui.Invalidate();
	}
}
