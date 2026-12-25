// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "Editor.h"

/*
==============================================================================

    Keys

==============================================================================
*/

/*
================
idEditor::DescribeToolKeys

While a key has the tool, all others are for it
================
*/
void idEditor::DescribeToolKeys( idKit &ui ) {
	if ( ui.Shortcut( KIT_KEY_ESCAPE ) ) {
		tool.Cancel();
		isGivenUp = true;
		Say( "Taken back" );
		return;
	}
	const auto found = viewports.find( lastArea );
	if ( !tool.IsByKey() || found == viewports.end() ) {
		return;
	}

	if ( ui.Shortcut( KIT_KEY_ENTER ) ) {
		FinishTool();
		return;
	}
	for ( int axis = 0; axis < 3; axis++ ) {
		if ( ui.Shortcut( static_cast<uint16_t>( 'X' + axis ) ) ) {
			tool.Limit( ToolView( found->second ), axis );
		}
	}
	for ( const char letter : std::string_view( "0123456789.-" ) ) {
		if ( ui.Shortcut( static_cast<uint16_t>( letter ) ) ) {
			tool.Type( letter );
		}
	}
	if ( ui.Shortcut( KIT_KEY_BACKSPACE ) ) {
		tool.EraseTyped();
	}
}

void idEditor::DescribeKeys( idKit &ui ) {
	if ( carry ) {
		if ( ui.Shortcut( KIT_KEY_ESCAPE ) && !carry->IsGivenUp() ) {
			carry->GiveUp();
			Say( "Taken back" );
		}
		return;
	}
	if ( tool.IsBusy() ) {
		DescribeToolKeys( ui );
		return;
	}
	if ( ui.Shortcut( KIT_KEY_F1 ) ) {
		isShowingKeys = !isShowingKeys;
	}
	if ( ui.Shortcut( 'Q', KIT_CTRL ) ) {
		soon.emplace_back( [this] { Quit(); } );
	}
	if ( level && ui.Shortcut( 'O', KIT_CTRL ) ) {
		ChooseMap();
	}

	// the letters steer it
	if ( IsMoving() && !isAnimated ) {
		return;
	}
	if ( level && level->IsOpen() && !chooser && !question && !isShowingKeys ) {
		const auto on = [&]( uint16_t key, uint8_t modifiers, auto function ) {
			if ( ui.Shortcut( key, modifiers ) ) {
				function();
			}
		};
		on( 'G', 0, [&] { BeginByKey( ui, editorTool_t::MOVE ); } );
		on( 'R', 0, [&] { BeginByKey( ui, editorTool_t::ROTATE ); } );
		on( 'S', 0, [&] { BeginByKey( ui, editorTool_t::SCALE ); } );
		for ( int i = 0; i < static_cast<int>( editorTool_t::COUNT ); i++ ) {
			on( static_cast<uint16_t>( '1' + i ), 0,
				[&] { tool.kind = static_cast<editorTool_t>( i ); } );
		}

		on( 'D', KIT_SHIFT, [&] { Duplicate(); } );
		on( KIT_KEY_DELETE, 0, [&] { Delete(); } );
		on( KIT_KEY_LEFT, 0, [&] { Nudge( -1, 0, 0 ); } );
		on( KIT_KEY_RIGHT, 0, [&] { Nudge( 1, 0, 0 ); } );
		on( KIT_KEY_UP, 0, [&] { Nudge( 0, 1, 0 ); } );
		on( KIT_KEY_DOWN, 0, [&] { Nudge( 0, -1, 0 ); } );
		on( KIT_KEY_PAGE_UP, 0, [&] { Nudge( 0, 0, 1 ); } );
		on( KIT_KEY_PAGE_DOWN, 0, [&] { Nudge( 0, 0, -1 ); } );

		if ( !jobs->IsRunning() ) {
			const auto start = [&]( int number, uint8_t modifiers,
								   std::function<void()> function ) {
				if ( ui.Shortcut(
						 static_cast<uint16_t>( KIT_KEY_F1 + number - 1 ),
						 modifiers ) ) {
					soon.push_back( std::move( function ) );
				}
			};
			start( 7, 0, [this] { Compile( false ); } );
			start( 5, 0, [this] { RunGame(); } );
			start( 5, KIT_CTRL, [this] { Compile( true ); } );
		}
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
		if ( ui.Shortcut( 'B' ) ) {
			ToggleAssets();
		}
		if ( ui.Shortcut( 'B', KIT_SHIFT ) ) {
			ShowInAssets();
		}
		if ( ui.Shortcut( KIT_KEY_ESCAPE ) ) {
			tool.HasPoints() ? tool.points.ChooseNone() : Select( {} );
		}
	}
	DescribeFaceKeys( ui );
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

/*
================
idEditor::DescribeKeyList

All of them, and what the mouse does
================
*/
void idEditor::DescribeKeyList( idKit &ui ) {
	struct help_t {
		std::string_view does;
		std::string_view keys;
	};
	static constexpr help_t HELP[] = {
		{ "Select, again for what is behind", "Click" },
		{ "Add to the selection or take away", "Shift + click" },
		{ "Select all in a box", "Drag" },
		{ "Move what is selected, or use a handle", "Drag it" },
		{ "Menu for what is selected, and to add", "Right click" },
		{ "Look around", "Right drag" },
		{ "Fly", "W A S D Q E while looking around" },
		{ "Orbit in the camera, pan in the others", "Middle or Alt + drag" },
		{ "Closer and farther, or the speed of flying", "Wheel" },
		{ "Look at the selection", "F" },
		{ "Move, rotate, size with the mouse", "G R S" },
		{ "    along one axis", "X Y Z" },
		{ "    by a number", "Digits" },
		{ "    done, or take it back", "Enter, Esc" },
		{ "Tool: move, rotate, size, brush", "1 2 3 4" },
		{ "    faces, points, cut", "5 6 7" },
		{ "Asset browser", "B" },
		{ "What the selection is made of, in it", "Shift+B" },
		{ "Move the texture of a face", "Arrows" },
		{ "Go on with it over the edge to another face", "Ctrl + click" },
		{ "Copy the look of a face, paste it", "Ctrl + C, Ctrl + V" },
		{ "Off the grid while dragging", "Ctrl" },
		{ "Smaller or larger grid, hide it", "[ ] 0" },
		{ "Move by a step of the grid", "Arrows, Page up, Page down" },
		{ "Duplicate, delete", "Shift + D, Del" },
		{ "Undo, redo", "Ctrl + Z, Ctrl + Shift + Z" },
		{ "Open, save, quit", "Ctrl + O, Ctrl + S, Ctrl + Q" },
		{ "Compile, play, both", "F7, F5, Ctrl + F5" },
	};

	const kitTheme_t &theme = ui.Theme();
	const idKitItem   page = ui.Column( { .width = KitGrow(),
		  .height = KitGrow(),
		  .padding = KitEdges( 24.0f ),
		  .gap = theme.padding } );
	page->look = kitLook_t::PANEL;

	KitHeading( ui, "Keys and mouse" );
	{
		const idKitItem row = ui.Row( {} );
		if ( KitButton( ui, "Back" ) || ui.Shortcut( KIT_KEY_ESCAPE ) ) {
			isShowingKeys = false;
			ui.Invalidate();
		}
	}
	const idKitItem table =
		ui.Column( { .width = KitFixed( 560.0f ), .height = KitGrow() } );
	KitList( ui, "Keys", static_cast<int>( std::size( HELP ) ),
		[&]( int row, idKitItem &item ) {
			item->text = HELP[row].does;
			KitLabel( ui, HELP[row].keys, { .tone = kitTone_t::MUTED } );
		} );
}
