// SPDX-License-Identifier: GPL-3.0-or-later

#include "FakePlatform.h"

/*
==============================================================================

    The tree

==============================================================================
*/

TEST( tree, ids ) {
	idKitTree first;
	idKitTree second;

	for ( idKitTree *tree : { &first, &second } ) {
		const int window = tree->Add( KIT_NO_NODE, kitRole_t::WINDOW, "" );
		if ( tree == &second ) {
			tree->Add( window, kitRole_t::BUTTON, "New" ); // moves the others
		}
		tree->Add( window, kitRole_t::BUTTON, "Save" );
		tree->Add( window, kitRole_t::LABEL, "Save" );
		tree->Add( window, kitRole_t::BUTTON, "Save" );
	}

	// the same as before, though in another place
	CHECK( first[1].id == second[2].id );
	CHECK( first[2].id == second[3].id );
	CHECK( first[3].id == second[4].id );

	// and all different
	CHECK( first[1].id != first[2].id );
	CHECK( first[1].id != first[3].id );
	CHECK_EQ( first.Find( first[3].id ), 3 );
	CHECK_EQ( first.Find( second[1].id ), KIT_NO_NODE );
}

TEST( tree, many ) {
	idKitTree tree;
	tree.Add( KIT_NO_NODE, kitRole_t::WINDOW, "" );
	for ( int i = 1; i < 5000; i++ ) {
		tree.Add( ( i - 1 ) / 10, kitRole_t::ROW, std::to_string( i % 7 ) );
	}

	for ( int i = 0; i < 5000; i++ ) {
		CHECK_EQ( tree.Find( tree[i].id ), i );
	}
}

TEST( tree, find ) {
	uiTest_t test( []( idKit &ui ) {
		for ( const char *name : { "Light", "Door" } ) {
			const idKitItem group = ui.Open( kitRole_t::SECTION, name );
			KitLabel( ui, "Delete" );
			KitButton( ui, "Delete" );
			KitButton( ui, "a:b" );
		}
	} );

	const idKitTree &tree = test.ui.Tree();
	CHECK_EQ( tree.Find( "Delete" ), 3 );
	CHECK_EQ( tree.Find( "Door > Delete" ), 7 );
	CHECK_EQ( tree.Find( "section:Door > button:Delete" ), 7 );
	CHECK_EQ( tree.Find( "Door > label:Delete" ), 6 );
	CHECK_EQ( tree.Find( "a:b" ), 4 );
	CHECK_EQ( tree.Find( "Window > Delete" ), KIT_NO_NODE );
}

TEST( tree, json ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem row = ui.Row();
		KitButton( ui, "Say \"hi\"", { .tip = "Tip", .disabled = true } );
	} );

	const std::string expected =
		"{\"role\":\"window\",\"label\":\"\",\"rect\":[0,0,400,300],"
		"\"children\":[{\"role\":\"button\",\"label\":\"Say \\\"hi\\\"\","
		"\"tip\":\"Tip\",\"rect\":[0,0,80,22],\"state\":[\"disabled\"]}]}";
	CHECK_EQ( test.ui.Tree().ToJson().c_str(), expected.c_str() );
}

/*
==============================================================================

    Input

==============================================================================
*/

TEST( input, click ) {
	int      presses = 0;
	uiTest_t test( [&]( idKit &ui ) {
		// before the button, so it shows whether it is asked again
		KitLabel( ui, std::to_string( presses ), { .key = "count" } );
		presses += KitButton( ui, "Press" );
		KitButton( ui, "Other" );
	} );

	test.Do( "click Press" );
	CHECK_EQ( presses, 1 );
	CHECK( test.ui.Tree()[1].text == "1" );
	CHECK( test.FocusLabel() == "Press" );

	// pressed here and let go there is no click
	test.Do( "drag Press 0 22" );
	CHECK_EQ( presses, 1 );
	test.Do( "drag Press 2 2" );
	CHECK_EQ( presses, 2 );

	test.Do( "key enter" );
	test.Do( "key space" );
	CHECK_EQ( presses, 4 );
	test.Do( "key ctrl+enter" );
	CHECK_EQ( presses, 4 );
}

TEST( input, manyEventsAtOnce ) {
	int      presses = 0;
	uiTest_t test( [&]( idKit &ui ) { presses += KitButton( ui, "Press" ); } );

	for ( int i = 0; i < 3; i++ ) {
		test.ui.Event( { .type = kitEventType_t::MOUSE_DOWN,
			.position = { 5.0f, 5.0f } } );
		test.ui.Event(
			{ .type = kitEventType_t::MOUSE_UP, .position = { 5.0f, 5.0f } } );
	}
	test.Frame();
	CHECK_EQ( presses, 3 );
}

TEST( input, disabled ) {
	int      presses = 0;
	uiTest_t test( [&]( idKit &ui ) {
		{
			const auto disabled = ui.Disabled( true );
			presses += KitButton( ui, "A" );
		}
		presses += KitButton( ui, "B", { .disabled = true } );
		KitButton( ui, "C" );
	} );

	test.Do( "click A" );
	test.Do( "click B" );
	CHECK_EQ( presses, 0 );

	// the keyboard doesn't stop there either
	test.Do( "key tab" );
	CHECK( test.FocusLabel() == "C" );
}

TEST( input, hoverIsWhatCanBeSeen ) {
	uiTest_t test( []( idKit &ui ) {
		{
			const idKitScrollArea area(
				ui, "area", { .height = KitFixed( 44.0f ) } );
			for ( const char *name : { "1", "2", "3", "4" } ) {
				KitButton( ui, name );
			}
		}
		KitButton( ui, "below" );
	} );

	// it is under the button "3", which the area cuts off
	test.Do( "hover below" );
	CHECK( test.Node( "below" ).Has( KIT_HOVERED ) );
	CHECK( !test.Node( "3" ).Has( KIT_HOVERED ) );
}

TEST( input, idle ) {
	int      described = 0;
	uiTest_t test( [&]( idKit &ui ) {
		described++;
		KitButton( ui, "Press", { .tip = "Tip" } );
	} );

	const int before = described;
	CHECK( !test.ui.NeedsFrame() );
	test.Frame();
	CHECK_EQ( described, before );

	// a mouse that moves over the same thing changes nothing
	test.Do( "hover Press" );
	const int hovering = described;
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_MOVE, .position = { 6.0f, 6.0f } } );
	test.Frame();
	CHECK_EQ( described, hovering );

	// it asks for one more frame, for the tip
	CHECK_NEAR( test.ui.NextWake(), 0.5, 1e-9 );
	test.platform.time = 0.6;
	CHECK( test.ui.NeedsFrame() );
	test.Frame();
	CHECK( test.Has( "tooltip:Tip" ) );
	CHECK( !test.ui.NeedsFrame() );
	CHECK( test.ui.NextWake() > 1e9 );
}

TEST( input, scroll ) {
	uiTest_t   test( []( idKit &ui ) {
        const idKitScrollArea area(
            ui, "area", { .height = KitFixed( 110.0f ) } );
        for ( int i = 0; i < 20; i++ ) {
            KitButton( ui, std::to_string( i ) );
        }
    } );
	const auto scroll = [&]() { return test.Node( "area" ).scrolled.y; };

	test.Do( "scroll area 1" );
	CHECK_EQ( scroll(), 66 );
	test.Do( "scroll area 100" );
	CHECK_EQ( scroll(), 440 - 110 );

	// the keyboard takes along what it goes to
	test.Do( "click 19" );
	test.Do( "key tab" );
	CHECK( test.FocusLabel() == "0" );
	CHECK_EQ( scroll(), 0 );
	test.Do( "key pagedown" );
	CHECK_EQ( scroll(), 88 );
	test.Do( "key end" );
	CHECK_EQ( scroll(), 330 );

	// the thumb is at the bottom and 28 high, half of its way is 41
	test.ui.Event( { .type = kitEventType_t::MOUSE_DOWN,
		.position = { 395.0f, 100.0f } } );
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_MOVE, .position = { 395.0f, 59.0f } } );
	test.ui.Event(
		{ .type = kitEventType_t::MOUSE_UP, .position = { 395.0f, 59.0f } } );
	test.Frame();
	CHECK_EQ( scroll(), 165 );
}

/*
==============================================================================

    Keyboard

==============================================================================
*/

TEST( focus, tab ) {
	uiTest_t test( []( idKit &ui ) {
		KitButton( ui, "first" );
		{
			const idKitItem group = ui.Row();
			group->flags |= KIT_ROVING;
			KitButton( ui, "a" );
			KitButton( ui, "b" );
			KitButton( ui, "c" );
		}
		KitButton( ui, "last" );
	} );

	const auto goes = [&]( const char *key, const char *to ) {
		test.Do( key );
		CHECK_EQ( test.FocusLabel().c_str(), to );
	};

	// a group is one stop, arrows go through it and around
	goes( "key tab", "first" );
	goes( "key tab", "a" );
	goes( "key right", "b" );
	goes( "key tab", "last" );
	goes( "key shift+tab", "a" );
	goes( "key left", "c" );
	goes( "key home", "a" );
	goes( "key end", "c" );
	goes( "key tab", "last" );
	goes( "key tab", "first" );
}

TEST( focus, bySight ) {
	uiTest_t test( []( idKit &ui ) {
		for ( const char *row : { "1", "2", "3" } ) {
			const idKitItem item = ui.Row( { .gap = 10.0f } );
			for ( const char *column : { "a", "b" } ) {
				KitButton( ui, std::string( column ) + row );
			}
		}
	} );

	test.Do( "click b1" );
	test.Do( "key down" );
	CHECK( test.FocusLabel() == "b2" );
	test.Do( "key left" );
	CHECK( test.FocusLabel() == "a2" );
	test.Do( "key down" );
	test.Do( "key down" );
	CHECK( test.FocusLabel() == "a3" );
	test.Do( "key right" );
	CHECK( test.FocusLabel() == "b3" );
}

TEST( focus, areas ) {
	uiTest_t test( []( idKit &ui ) {
		for ( const char *name : { "View", "Outliner", "Inspector" } ) {
			const idKitItem area = ui.Open( kitRole_t::AREA, name );
			KitButton( ui, std::string( name ) + "1" );
			KitButton( ui, std::string( name ) + "2" );
		}
	} );

	test.Do( "click Outliner2" );
	test.Do( "key F6" );
	CHECK( test.FocusLabel() == "Inspector1" );
	test.Do( "key F6" );
	CHECK( test.FocusLabel() == "View1" );
	test.Do( "key shift+F6" );
	CHECK( test.FocusLabel() == "Inspector1" );
}

TEST( focus, shortcut ) {
	int      saves = 0;
	int      taken = 0;
	uiTest_t test( [&]( idKit &ui ) {
		saves += ui.Shortcut( 'S', KIT_CTRL );

		idKitItem item = ui.Open( kitRole_t::BUTTON, "greedy" );
		item->text = item->label;
		ui.Behave( item );
		taken += ui.TakeKey( item.Id(), 'S', KIT_CTRL );
	} );

	test.Do( "key ctrl+s" );
	test.Do( "key s" );
	CHECK_EQ( saves, 1 );

	// who has the keyboard goes first, wherever it is described
	test.Do( "click greedy" );
	test.Do( "key ctrl+s" );
	CHECK_EQ( saves, 1 );
	CHECK_EQ( taken, 1 );
}

TEST( focus, popup ) {
	int      chosen = 0;
	uiTest_t test( [&]( idKit &ui ) {
		KitButton( ui, "other" );

		idKitItem owner = ui.Open( kitRole_t::BUTTON, "owner" );
		owner->text = owner->label;
		if ( ui.Behave( owner ).clicked ) {
			ui.OpenPopup( owner.Id() );
		}
		if ( const auto popup = ui.Popup( owner, kitRole_t::MENU, {} ) ) {
			KitButton( ui, "one" );
			if ( KitButton( ui, "two" ) ) {
				chosen++;
				ui.ClosePopups();
			}
		}
	} );

	// the keyboard goes in, stays in, and comes back
	test.Do( "click owner" );
	CHECK( test.FocusLabel() == "one" );
	test.Do( "key tab" );
	test.Do( "key tab" );
	CHECK( test.FocusLabel() == "one" );
	test.Do( "key escape" );
	CHECK( !test.Has( "one" ) );
	CHECK( test.FocusLabel() == "owner" );

	test.Do( "key enter" );
	test.Do( "click two" );
	CHECK_EQ( chosen, 1 );
	CHECK( !test.Has( "one" ) );

	// a click beside it only closes it
	test.Do( "click owner" );
	test.Do( "click other" );
	CHECK( !test.Has( "one" ) );
	CHECK( test.FocusLabel() == "owner" );
}

/*
==============================================================================

    Themes

==============================================================================
*/

TEST( theme, contrast ) {
	CHECK_NEAR( KitTheme_Contrast(
					kitColor_t::Hex( 0x000000 ), kitColor_t::Hex( 0xffffff ) ),
		21.0, 0.01 );

	for ( const kitTheme_t *theme : { &KitTheme_Dark(), &KitTheme_Light() } ) {
		const auto check = [&]( kitColor_t ink, kitColor_t paper, float least,
							   const char *what ) {
			const float contrast = KitTheme_Contrast( ink, paper );
			if ( contrast < least ) {
				idTest::Fail( std::string( theme->name ).c_str(), 0,
					va( "%s has %.2f", what, contrast ) );
			}
		};

		// AA: text needs 4.5, and what tells states apart 3
		for ( const kitColor_t paper : { theme->panel, theme->header,
				  theme->popup, theme->field, theme->fieldHover, theme->button,
				  theme->buttonHover, theme->buttonHeld } ) {
			check( theme->text, paper, 4.5f, "text" );
		}
		for ( const kitColor_t paper : { theme->panel, theme->header,
				  theme->popup, theme->field, theme->fieldHover } ) {
			check( theme->muted, paper, 4.5f, "muted text" );
			check( theme->focus, paper, 3.0f, "focus" );
		}
		for ( const kitColor_t paper : { theme->panel, theme->popup } ) {
			check( theme->good, paper, 4.5f, "good" );
			check( theme->bad, paper, 4.5f, "bad" );
			check( theme->disabled, paper, 3.0f, "disabled text" );
		}
		check( theme->accentInk, theme->accent, 4.5f, "on accent" );
		check( theme->accentInk, theme->accentHover, 4.5f, "on accent" );
		check( theme->chosenInk, theme->chosen, 4.5f, "chosen" );
	}
}

// A view of a scene: each button does something else, keys go on while held
TEST( input, anyButton ) {
	kitSignal_t last;
	int         clicks = 0;

	uiTest_t test( [&]( idKit &ui ) {
		idKitItem view = ui.Open( kitRole_t::IMAGE, "View" );
		view->layout = { .width = KitFixed( 100.0f ),
			.height = KitFixed( 50.0f ) };

		last = ui.Behave( view, KIT_FOCUSABLE | KIT_ANY_BUTTON );
		clicks += last.clicked;
	} );

	test.Do( "press right View @ 0.5 0.5" );
	CHECK( last.held );
	CHECK( last.button == kitButton_t::RIGHT );

	test.Do( "shift+move View @ 0.75 0.5" );
	CHECK( last.dragged );
	CHECK_EQ( last.drag.x, 25.0f );
	CHECK_EQ( last.modifiers, KIT_SHIFT );

	test.Do( "hold W" );
	CHECK( test.ui.IsKeyDown( 'W' ) );
	test.Do( "let W" );
	CHECK( !test.ui.IsKeyDown( 'W' ) );

	test.Do( "release" );
	CHECK( !last.held );
	CHECK_EQ( clicks, 1 );

	// another window has the keyboard, and the key goes up there
	test.Do( "hold W" );
	test.ui.Event( { .type = kitEventType_t::LEAVE } );
	test.Frame();
	CHECK( !test.ui.IsKeyDown( 'W' ) );
}
