// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../toolkit/KitAreas.h"
#include "../../toolkit/KitLists.h"
#include "../../toolkit/KitMenus.h"

#include "FakePlatform.h"

/*
==============================================================================

    Buttons that keep a value

==============================================================================
*/

TEST( widget, toggles ) {
	bool     snap = false;
	bool     grid = true;
	int      space = 0;
	uiTest_t test( [&]( idKit &ui ) {
		constexpr std::string_view SPACES[] = { "World", "Local", "View" };

		KitCheckbox( ui, "Snap", snap );
		KitToggle( ui, "Grid", grid );
		KitChoice( ui, "Space", space, SPACES );
	} );

	test.Do( "click Snap" );
	test.Do( "click Grid" );
	CHECK( snap && !grid );
	CHECK( test.Node( "Snap" ).Has( KIT_CHECKED ) );
	CHECK( !test.Node( "Grid" ).Has( KIT_CHECKED ) );

	test.Do( "click Space > View" );
	CHECK_EQ( space, 2 );
	test.Do( "key right" );
	test.Do( "key right" );
	test.Do( "key space" );
	CHECK_EQ( space, 1 );
}

TEST( widget, section ) {
	double   x = 0.0;
	uiTest_t test( [&]( idKit &ui ) {
		if ( const idKitSection section( ui, "Transform" ); section ) {
			KitNumber( ui, "X", x );
		}
		if ( const idKitSection section( ui, "Shadows", false ); section ) {
			KitButton( ui, "Bake" );
		}
	} );

	CHECK( test.Has( "Transform > X" ) );
	CHECK( !test.Has( "Bake" ) );

	test.Do( "click Shadows" );
	test.Do( "click Transform" );
	CHECK( !test.Has( "X" ) );
	CHECK( test.Has( "Bake" ) );
	test.Do( "key right" );
	CHECK( test.Has( "X" ) );
}

TEST( widget, tabs ) {
	int      tab = 0;
	uiTest_t test( [&]( idKit &ui ) {
		constexpr std::string_view TABS[] = { "One", "Two", "Three" };
		KitTabs( ui, "Pages", tab, TABS );
		KitButton( ui, "On " + std::string( TABS[tab] ) );
	} );

	test.Do( "click Two" );
	CHECK( test.Has( "On Two" ) );
	test.Do( "key right" );
	CHECK( test.Has( "On Three" ) );
	test.Do( "key right" );
	CHECK_EQ( tab, 0 );
}

/*
==============================================================================

    Text and numbers

==============================================================================
*/

TEST( widget, textField ) {
	std::string name = "light_1";
	kitEdit_t   last = KIT_EDIT_NONE;
	uiTest_t    test( [&]( idKit &ui ) {
        const kitEdit_t edit = KitTextField( ui, "Name", name );
        last = edit != KIT_EDIT_NONE ? edit : last;
        KitButton( ui, "Other" );
    } );

	// a click puts the caret: 6 of padding, 8 for each letter
	test.ui.Event( { .type = kitEventType_t::MOUSE_DOWN,
		.position = { 6.0f + 5 * 8.0f, 5.0f } } );
	test.ui.Event( { .type = kitEventType_t::MOUSE_UP,
		.position = { 6.0f + 5 * 8.0f, 5.0f } } );
	test.Do( "type _двері" );
	CHECK( test.Node( "Name" ).text == "light_двері_1" );
	CHECK( name == "light_1" );
	CHECK( test.platform.textInput.has_value() );
	CHECK( test.platform.cursor == kitCursor_t::TEXT );

	// leaving takes it over
	test.Do( "key tab" );
	CHECK( name == "light_двері_1" );
	CHECK_EQ( last, KIT_EDIT_DONE );
	CHECK( !test.platform.textInput );

	// coming back by keyboard selects all, escape gives up
	last = KIT_EDIT_NONE;
	test.Do( "key shift+tab" );
	test.Do( "type new" );
	CHECK( test.Node( "Name" ).text == "new" );
	test.Do( "key escape" );
	CHECK( test.Node( "Name" ).text == "light_двері_1" );
	CHECK( name == "light_двері_1" );
	CHECK_EQ( last, KIT_EDIT_NONE );

	test.Do( "type a" );
	test.Do( "key enter" );
	CHECK( name == "a" );
	CHECK_EQ( last, KIT_EDIT_DONE );
}

TEST( widget, textFieldSelection ) {
	std::string name = "one two";
	uiTest_t    test( [&]( idKit &ui ) { KitTextField( ui, "Name", name ); } );

	const auto mouse = [&]( kitEventType_t type, float x, int clicks = 1 ) {
		test.ui.Event( { .type = type,
			.position = { 6.0f + x * 8.0f, 5.0f },
			.clicks = clicks } );
		test.Frame();
	};

	mouse( kitEventType_t::MOUSE_DOWN, 0.0f );
	mouse( kitEventType_t::MOUSE_MOVE, 3.0f );
	mouse( kitEventType_t::MOUSE_UP, 3.0f );
	test.Do( "key ctrl+x" );
	CHECK( test.platform.clipboard == "one" );

	mouse( kitEventType_t::MOUSE_DOWN, 2.0f, 2 );
	mouse( kitEventType_t::MOUSE_UP, 2.0f, 2 );
	test.Do( "key ctrl+v" );
	CHECK( test.Node( "Name" ).text == " one" );
	test.Do( "key ctrl+z" );
	test.Do( "key ctrl+z" );
	CHECK( test.Node( "Name" ).text == "one two" );
}

TEST( widget, textFieldAmongCommands ) {
	std::string name;
	int         numCommands = 0;
	uiTest_t    test( [&]( idKit &ui ) {
        KitTextField( ui, "Name", name, { .leaves = true, .begins = true } );
        numCommands += ui.Shortcut( '1' );
    } );

	// it has the keyboard at once, and enter gives it back
	test.Do( "type a" );
	test.Do( "key 1" );
	CHECK_EQ( numCommands, 0 );
	test.Do( "key enter" );
	test.Do( "key 1" );
	CHECK( name == "a" );
	CHECK_EQ( numCommands, 1 );
}

TEST( widget, textFieldScrolls ) {
	std::string name( 100, 'a' );
	uiTest_t    test( [&]( idKit &ui ) {
        KitTextField( ui, "Name", name, {}, { .width = KitFixed( 100.0f ) } );
    } );

	// the caret stays inside, at both ends
	test.Do( "key tab" );
	CHECK_RECT( test.ui.Tree().caret, 93, 3, 1, 16 );
	test.Do( "key home" );
	CHECK_RECT( test.ui.Tree().caret, 6, 3, 1, 16 );
}

TEST( widget, liveText ) {
	std::string filter;
	uiTest_t    test( [&]( idKit &ui ) {
        KitTextField(
            ui, "Filter", filter, { .hint = "Search", .live = true } );
    } );

	CHECK( test.Node( "Filter" ).hint == "Search" );
	test.Do( "key tab" );
	test.Do( "type do" );
	CHECK( filter == "do" );
	test.Do( "key escape" );
	CHECK( filter.empty() );
}

TEST( widget, number ) {
	double    x = 1.0;
	kitEdit_t last = KIT_EDIT_NONE;
	int       numChanges = 0;
	uiTest_t  test( [&]( idKit &ui ) {
        const kitEdit_t edit =
            KitNumber( ui, "X", x, { .step = 0.5, .decimals = 2 } );
        numChanges += edit != KIT_EDIT_NONE;
        last = edit != KIT_EDIT_NONE ? edit : last;
        KitButton( ui, "Other" );
    } );
	CHECK( test.Node( "X" ).value == "1.00" );

	// a drag changes it on the way, and is done at its end
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_DOWN, .position = { 200.0f, 5.0f } } );
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_MOVE, .position = { 210.0f, 5.0f } } );
	test.Frame();
	CHECK_NEAR( x, 6.0, 1e-9 );
	CHECK_EQ( last, KIT_EDIT_CHANGING );
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_UP, .position = { 210.0f, 5.0f } } );
	test.Frame();
	CHECK_NEAR( x, 6.0, 1e-9 );
	CHECK_EQ( last, KIT_EDIT_DONE );
	CHECK_EQ( numChanges, 2 );

	test.Do( "key right" );
	CHECK_NEAR( x, 6.5, 1e-9 );
	test.Do( "key ctrl+left" );
	CHECK_NEAR( x, 1.5, 1e-9 );

	// a click types, with a comma as well
	test.Do( "click X" );
	CHECK( test.Node( "X" ).text == "1.50" );
	test.Do( "type -2,25" );
	test.Do( "key enter" );
	CHECK_NEAR( x, -2.25, 1e-9 );

	// so does a digit, and nonsense changes nothing
	test.Do( "type 7" );
	test.Do( "key tab" );
	CHECK_NEAR( x, 7.0, 1e-9 );
	test.Do( "click X" );
	test.Do( "type abc" );
	test.Do( "key enter" );
	CHECK_NEAR( x, 7.0, 1e-9 );

	// up and down step while typing
	test.Do( "click X" );
	test.Do( "key up" );
	CHECK_NEAR( x, 7.5, 1e-9 );
	CHECK( test.Node( "X" ).text == "7.50" );
	test.Do( "key escape" );
	test.Do( "key left" );
	CHECK_NEAR( x, 7.0, 1e-9 );
}

TEST( widget, shortNumber ) {
	double   x = -2272.0;
	uiTest_t test(
		[&]( idKit &ui ) { KitNumber( ui, "X", x, { .isShort = true } ); } );

	const auto shown = [&]( double value ) {
		x = value;
		test.ui.Invalidate();
		test.Frame();
		return std::string( test.Node( "X" ).value );
	};
	CHECK( test.Node( "X" ).value == "-2272" );
	CHECK( shown( 0.5 ) == "0.5" );
	CHECK( shown( 100.0 ) == "100" );
	CHECK( shown( -0.0001 ) == "0" );
}

TEST( widget, slider ) {
	double   part = 0.25;
	uiTest_t test( [&]( idKit &ui ) {
		KitNumber( ui, "Part", part, { .min = 0.0, .max = 1.0, .step = 0.01 } );
	} );

	// all of it is as wide as the field, 400
	CHECK_NEAR( test.Node( "Part" ).fraction, 0.25, 1e-6 );
	test.Do( "drag Part 100 0" );
	CHECK_NEAR( part, 0.5, 1e-9 );
	test.Do( "drag Part 5000 0" );
	CHECK_NEAR( part, 1.0, 1e-9 );
}

TEST( widget, swatch ) {
	kitColor_t color = kitColor_t::Hex( 0x102030 );
	uiTest_t   test( [&]( idKit &ui ) { KitSwatch( ui, "Color", color ); } );

	CHECK( test.Node( "Color" ).value == "#102030" );
	test.Do( "click Color" );
	test.Do( "click Hex" );
	test.Do( "key ctrl+a" );
	test.Do( "type ff8000" );
	test.Do( "key enter" );
	CHECK( color == kitColor_t::Hex( 0xff8000 ) );
	test.Do( "click Hex" );
	test.Do( "type 12" );
	test.Do( "key enter" );
	CHECK( color == kitColor_t::Hex( 0xff8000 ) );
	test.Do( "key escape" );
	CHECK( !test.Has( "Hex" ) );
}

/*
==============================================================================

    Menus

==============================================================================
*/

TEST( menu, bar ) {
	std::string done;
	uiTest_t    test( [&]( idKit &ui ) {
        {
            const idKitItem bar = KitMenuBar( ui );
            if ( const idKitMenu file = KitMenu( ui, "File" ); file ) {
                if ( KitMenuItem( ui, "Save", { .shortcut = "Ctrl+S" } ) ) {
                    done += "save ";
                }
                if ( const idKitMenu recent = KitSubmenu( ui, "Recent" );
                    recent ) {
                    if ( KitMenuItem( ui, "a.map" ) ) {
                        done += "a ";
                    }
                }
                KitMenuItem( ui, "Quit" );
            }
            if ( const idKitMenu edit = KitMenu( ui, "Edit" ); edit ) {
                if ( KitMenuItem( ui, "Undo" ) ) {
                    done += "undo ";
                }
            }
        }
        if ( ui.Shortcut( 'S', KIT_CTRL ) ) {
            done += "shortcut ";
        }
    } );

	test.Do( "click File" );
	CHECK( test.FocusLabel() == "Save" );
	test.Do( "click Save" );
	CHECK( !test.Has( "Save" ) );

	// by keyboard, through the menu inside
	test.Do( "key down" );
	test.Do( "key down" );
	CHECK( test.FocusLabel() == "Recent" );
	test.Do( "key right" );
	CHECK( test.FocusLabel() == "a.map" );
	test.Do( "key left" );
	CHECK( test.FocusLabel() == "Recent" );
	test.Do( "key enter" );
	test.Do( "key enter" );
	CHECK( !test.Has( "Recent" ) );

	// the mouse and the arrows go to the menu beside
	test.Do( "click File" );
	test.Do( "hover Edit" );
	CHECK( test.Has( "Undo" ) );
	CHECK( !test.Has( "Save" ) );
	test.Do( "key left" );
	CHECK( test.Has( "Save" ) );
	test.Do( "key right" );
	test.Do( "key enter" );
	test.Do( "key ctrl+s" );
	CHECK_EQ( done.c_str(), "save a undo shortcut " );
}

// what is open comes before a shortcut of the program
TEST( menu, escape ) {
	int      escapes = 0;
	uiTest_t test( [&]( idKit &ui ) {
		if ( const idKitMenu menu = KitMenu( ui, "File" ); menu ) {
			KitMenuItem( ui, "Save" );
		}
		escapes += ui.Shortcut( KIT_KEY_ESCAPE );
	} );

	test.Do( "click File" );
	test.Do( "key escape" );
	CHECK( !test.Has( "Save" ) );
	CHECK_EQ( escapes, 0 );
	test.Do( "key escape" );
	CHECK_EQ( escapes, 1 );
}

TEST( menu, submenuByMouse ) {
	bool     found = false;
	uiTest_t test( [&]( idKit &ui ) {
		const idKitMenu menu = KitMenu( ui, "Add" );
		if ( menu ) {
			if ( const idKitMenu lights = KitSubmenu( ui, "Light" ); lights ) {
				found |= KitMenuItem( ui, "Point" );
			}
			KitMenuItem( ui, "Door" );
		}
	} );

	test.Do( "click Add" );
	test.Do( "hover menu-item:Light" );
	CHECK( test.Has( "Point" ) );
	test.Do( "hover Door" );
	CHECK( !test.Has( "Point" ) );
	test.Do( "hover menu-item:Light" );
	test.Do( "click Point" );
	CHECK( found );
	CHECK( !test.Has( "Door" ) );
}

TEST( menu, dropdown ) {
	int      chosen = 1;
	uiTest_t test( [&]( idKit &ui ) {
		constexpr std::string_view NAMES[] = { "Nearest", "Linear", "Cubic" };
		KitDropdown( ui, "Filter", chosen, NAMES );
	} );

	CHECK( test.Node( "Filter" ).value == "Linear" );
	test.Do( "click Filter" );
	CHECK( test.FocusLabel() == "Linear" );
	test.Do( "key down" );
	test.Do( "key enter" );
	CHECK_EQ( chosen, 2 );

	test.Do( "key left" );
	CHECK_EQ( chosen, 1 );
	test.Do( "key enter" );
	test.Do( "click Nearest" );
	CHECK_EQ( chosen, 0 );
	CHECK( test.FocusLabel() == "Filter" );
}

TEST( menu, context ) {
	bool     deleted = false;
	uiTest_t test( [&]( idKit &ui ) {
		const idKitItem group = ui.Open( kitRole_t::GROUP, "Panel" );
		group->flags |= KIT_HIT;
		KitButton( ui, "Inside" );
		if ( const auto menu = KitContextMenu( ui, group, "Panel menu" ) ) {
			deleted |= KitMenuItem( ui, "Delete" );
		}
	} );

	test.Do( "menu Inside" );
	CHECK_RECT( test.Node( "menu:Panel menu" ), 200, 11, 120, 30 );
	test.Do( "click Delete" );
	CHECK( deleted );

	test.Do( "click Inside" );
	test.Do( "key menu" );
	CHECK( test.Has( "Delete" ) );
}

/*
==============================================================================

    Lists

==============================================================================
*/

// the click ends the typing, and is for the list as well
TEST( list, clickAfterTyping ) {
	std::string text;
	int         chosen = -1;
	uiTest_t    test( [&]( idKit &ui ) {
        KitTextField( ui, "Search", text, { .live = true } );
        const kitListEvent_t event =
            KitList( ui, "List", 3, [&]( int row, idKitItem &item ) {
                item->text = ui.Keep( "row " + std::to_string( row ) );
            } );
        if ( event.type == kitListEvent_t::CHOOSE ) {
            chosen = event.row;
        }
    } );

	test.Do( "click Search" );
	test.Do( "type row" );
	test.Do( "click row 1" );
	CHECK( text == "row" );
	CHECK_EQ( chosen, 1 );
}

TEST( list, menuIsAboutTheRowBelow ) {
	int      chosen = 0;
	uiTest_t test( [&]( idKit &ui ) {
		const idKitItem      around = ui.Column( { .height = KitGrow() } );
		const kitListEvent_t event =
			KitList( ui, "List", 3, [&]( int row, idKitItem &item ) {
				item->text = ui.Keep( "row " + std::to_string( row ) );
			} );
		if ( event.type == kitListEvent_t::CHOOSE ) {
			chosen = event.row;
		}
		if ( const auto menu = KitContextMenu( ui, around, "Row" ) ) {
			KitMenuItem( ui, "Delete" );
		}
	} );

	test.Do( "menu row 2" );
	CHECK( test.Has( "Delete" ) );
	CHECK_EQ( chosen, 2 );
}

TEST( list, onlyWhatCanBeSeen ) {
	int      numDescribed = 0;
	int      chosen = -1;
	int      opened = -1;
	uiTest_t test( [&]( idKit &ui ) {
		numDescribed = 0;
		const kitListEvent_t event = KitList( ui, "Rows", 100000,
			[&]( int row, idKitItem &item ) {
				item->text = ui.Keep( "row " + std::to_string( row ) );
				item->Set( KIT_SELECTED, row == chosen );
				numDescribed++;
			},
			{ .height = KitGrow() } );
		if ( event.type == kitListEvent_t::CHOOSE ) {
			chosen = event.row;
		}
		if ( event.type == kitListEvent_t::OPEN ) {
			opened = event.row;
		}
	} );

	// 300 high, and one row more at each end
	CHECK_EQ( numDescribed, 15 );
	CHECK_EQ( test.Node( "Rows" ).content.y, 2200000 );

	test.Do( "click row 3" );
	CHECK_EQ( chosen, 3 );
	test.Do( "key end" );
	CHECK_EQ( chosen, 99999 );
	CHECK_RECT( test.Node( "row 99999" ), 0, 278, 390, 22 );
	CHECK( test.Node( "row 99999" ).Has( KIT_SELECTED ) );
	test.Do( "key pageup" );
	CHECK_EQ( chosen, 99987 );
	test.Do( "key enter" );
	CHECK_EQ( opened, 99987 );

	test.Do( "key home" );
	test.Do( "double click row 5" );
	CHECK_EQ( opened, 5 );
	CHECK_EQ( chosen, 5 );
}

TEST( list, grid ) {
	kitListEvent_t last;
	int            numDescribed = 0;
	uiTest_t       test( [&]( idKit &ui ) {
        numDescribed = 0;
        const kitListEvent_t event = KitGrid( ui, "Tiles", 1000,
				  { 100.0f, 60.0f }, [&]( int tile, idKitItem &item ) {
                item->label = ui.Keep( "tile " + std::to_string( tile ) );
                numDescribed++;
            } );
        last = event.type != kitListEvent_t::NONE ? event : last;
    } );

	// 390 wide, so three in a line, and a line more at each end
	CHECK_EQ( numDescribed, 21 );
	CHECK_EQ( test.Node( "Tiles" ).content.y, 334 * 60 );
	CHECK_RECT( test.Node( "tile 4" ), 130, 60, 130, 60 );

	test.Do( "click tile 4" );
	CHECK_EQ( last.type, kitListEvent_t::CHOOSE );
	CHECK_EQ( last.row, 4 );
	test.Do( "key down" );
	CHECK_EQ( last.row, 7 );
	test.Do( "key left" );
	CHECK_EQ( last.row, 6 );

	// the last one is alone in its line, and as wide as the others
	test.Do( "key end" );
	CHECK_RECT( test.Node( "tile 999" ), 0, 240, 130, 60 );
	test.Do( "key enter" );
	CHECK_EQ( last.type, kitListEvent_t::OPEN );
	CHECK_EQ( last.row, 999 );

	// taken along, out of the grid and into it again
	test.Do( "key home" );
	test.Do( "press tile 1" );
	CHECK_EQ( last.type, kitListEvent_t::CHOOSE );
	test.Do( "move tile 2" );
	CHECK_EQ( last.type, kitListEvent_t::DRAG );
	CHECK_EQ( last.row, 1 );
	test.Do( "release" );
	CHECK_EQ( last.type, kitListEvent_t::DROP );
	CHECK_EQ( last.row, 1 );
}

TEST( list, becomesShorter ) {
	int      num = 100;
	uiTest_t test( [&]( idKit &ui ) {
		KitList( ui, "Rows", num,
			[&]( int row, idKitItem &item ) {
				item->text = ui.Keep( std::to_string( row ) );
			},
			{ .height = KitGrow() } );
	} );

	test.Do( "click 0" );
	test.Do( "key end" );
	num = 2;
	test.ui.Invalidate();
	test.Frame();
	CHECK_RECT( test.Node( "row:1" ), 0, 22, 390, 22 );

	num = 0;
	test.ui.Invalidate();
	test.Frame();
	test.Do( "key down" );
	CHECK( !test.Has( "row:0" ) );
}

TEST( list, outline ) {
	// world > ( light, door > ( handle, lock ) ), other
	idKitOutline outline;
	outline.SetDepths( { 0, 1, 1, 2, 2, 0 } );
	CHECK_EQ( outline.NumRows(), 6 );
	CHECK( outline.HasChildren( 0 ) && outline.HasChildren( 2 ) );
	CHECK( !outline.HasChildren( 1 ) && !outline.HasChildren( 5 ) );

	outline.Toggle( 2 );
	CHECK_EQ( outline.NumRows(), 4 );
	CHECK_EQ( outline.RowOf( 5 ), 3 );
	CHECK_EQ( outline.RowOf( 3 ), -1 );

	// what is closed inside of something closed stays so
	outline.Toggle( 0 );
	CHECK_EQ( outline.NumRows(), 2 );
	outline.Toggle( 0 );
	CHECK_EQ( outline.NumRows(), 4 );

	outline.Reveal( 4 );
	CHECK_EQ( outline.RowOf( 4 ), 4 );
}

TEST( list, tree ) {
	idKitOutline outline;
	outline.SetDepths( { 0, 1, 1, 0 } );
	int      chosen = 0;
	uiTest_t test( [&]( idKit &ui ) {
		const kitListEvent_t event = KitList( ui, "Tree", outline.NumRows(),
			[&]( int row, idKitItem &item ) {
				const int i = outline.ItemOf( row );
				item->text = ui.Keep( "item " + std::to_string( i ) );
				item->depth = outline.Depth( i );
				item->Set( KIT_EXPANDABLE, outline.HasChildren( i ) );
				item->Set( KIT_EXPANDED,
					outline.HasChildren( i ) && outline.IsOpen( i ) );
			},
			{ .height = KitGrow() } );
		if ( event.type == kitListEvent_t::TOGGLE ) {
			outline.Toggle( outline.ItemOf( event.row ) );
		} else if ( event.type == kitListEvent_t::CHOOSE ) {
			chosen = outline.ItemOf( event.row );
		}
	} );

	test.Do( "click item 0" );
	test.Do( "key left" );
	CHECK( !test.Has( "item 1" ) );
	test.Do( "key down" );
	CHECK_EQ( chosen, 3 );
	test.Do( "key up" );
	test.Do( "key right" );
	CHECK( test.Has( "item 1" ) );

	// the arrow in front of it
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_DOWN, .position = { 8.0f, 10.0f } } );
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_UP, .position = { 8.0f, 10.0f } } );
	test.Frame();
	CHECK( !test.Has( "item 1" ) );
}

/*
==============================================================================

    Areas

==============================================================================
*/

TEST( areas, splitAndClose ) {
	idKitAreas areas( 7 );
	CHECK( areas.ToText() == "7" );
	CHECK( !areas.CanClose( areas.All()[0] ) );

	const int first = areas.All()[0];
	const int second = areas.Split( first, kitAxis_t::X, 0.25f );
	areas.SetContent( second, 1 );
	const int third = areas.Split( second, kitAxis_t::Y );
	areas.SetContent( third, 2 );
	CHECK( areas.ToText() == "x0.25(7,y0.5(1,2))" );
	CHECK_EQ( areas.NumAreas(), 3 );

	// the first can take the room of nobody but both of the others
	CHECK( areas.CanJoin( second, third ) );
	CHECK( areas.CanJoin( third, first ) );
	CHECK( !areas.CanJoin( first, third ) );

	areas.Close( first );
	CHECK( areas.ToText() == "y0.5(1,2)" );
	areas.Close( third );
	CHECK( areas.ToText() == "1" );
}

TEST( areas, text ) {
	for ( const char *text : { "0", "x0.25(7,y0.5(1,2))" } ) {
		const auto areas = idKitAreas::FromText( text );
		CHECK( areas && areas->ToText() == text );
	}
	for ( const char *text :
		{ "", "x", "x0.5", "x0.5(1", "x2(1,2)", "x0.5(1,2)3", "-1" } ) {
		CHECK( !idKitAreas::FromText( text ) );
	}
}

TEST( areas, widget ) {
	idKitAreas areas;
	uiTest_t   test( [&]( idKit &ui ) {
        KitAreas( ui, areas, [&]( idKitAreas::area_t area, idKitItem &item ) {
            item->label =
                ui.Keep( "A" + std::to_string( areas.Content( area ) ) );
            const idKitAreaHeader header( ui, areas, area );
            KitLabel( ui, "name" );
        } );
    } );

	test.Do( "click A0 > Area" );
	test.Do( "click Split left and right" );
	CHECK( areas.ToText() == "x0.5(0,0)" );
	areas.SetContent( areas.All()[1], 1 );
	test.ui.Invalidate();
	test.Frame();
	CHECK_RECT( test.Node( "A1" ), 202, 0, 198, 300 );

	// the line between them moves, by mouse and by keyboard
	test.Do( "drag splitter: 100 0" );
	CHECK( areas.ToText() == "x0.75(0,1)" );
	test.Do( "key left" );
	CHECK( areas.ToText() == "x0.73(0,1)" );
	test.Do( "drag splitter: -1000 0" );
	CHECK( areas.ToText() == "x0.15(0,1)" );

	// the button is dragged down into its area, then onto the other
	test.Do( "drag A1 > Area 0 150" );
	CHECK_EQ( areas.NumAreas(), 3 );
	CHECK( areas.ToText().starts_with( "x0.15(0,y0.5" ) );
	test.Do( "drag A1 > Area 0 200" );
	CHECK( areas.ToText() == "x0.15(0,1)" );
	test.Do( "drag A1 > Area -360 0" );
	CHECK( areas.ToText() == "1" );
}

// a number says its name only if nothing beside it does
TEST( widget, property ) {
	double   value = 2.0;
	uiTest_t test( [&]( idKit &ui ) {
		{
			const idKitItem row = KitProperty( ui, "Width" );
			KitNumber( ui, "Width", value, { .decimals = 0 } );
		}
		KitNumber( ui, "Height", value, { .decimals = 0 } );
	} );

	CHECK( test.Node( "number:Width" ).text == "2" );
	CHECK( test.Node( "number:Height" ).text == "Height" );
}
