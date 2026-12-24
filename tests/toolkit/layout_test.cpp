// SPDX-License-Identifier: GPL-3.0-or-later

#include "FakePlatform.h"

// a box that is found by its label
static void Box( idKit &ui, const char *label, kitSize_t width,
	kitSize_t height = KitFixed( 20.0f ) ) {
	const idKitItem item = ui.Open( kitRole_t::IMAGE, label );
	item->layout.width = width;
	item->layout.height = height;
}

TEST( layout, row ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem row = ui.Row( { .padding = KitEdges( 10.0f ),
			.gap = 5.0f,
			.align = kitAlign_t::CENTER } );
		Box( ui, "fixed", KitFixed( 40.0f ), KitFixed( 30.0f ) );
		Box( ui, "one", KitGrow() );
		Box( ui, "three", KitGrow( 3.0f ) );
	} );

	// 400 without padding, gaps and the fixed one are 330 to share
	CHECK_RECT( test.Node( "fixed" ), 10, 10, 40, 30 );
	CHECK_RECT( test.Node( "one" ), 55, 15, 83, 20 );
	CHECK_RECT( test.Node( "three" ), 143, 15, 247, 20 );
}

TEST( layout, column ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem column = ui.Column( { .height = KitGrow() } );
		Box( ui, "top", KitFit() );
		Box( ui, "middle", KitFit( 0.0f, 100.0f ), KitGrow() );
		Box( ui, "bottom", KitFixed( 50.0f ) );
	} );

	CHECK_RECT( test.Node( "top" ), 0, 0, 400, 20 );
	CHECK_RECT( test.Node( "middle" ), 0, 20, 100, 260 );
	CHECK_RECT( test.Node( "bottom" ), 0, 280, 50, 20 );
}

TEST( layout, justify ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem column = ui.Column();
		{
			const idKitItem row = ui.Row( { .justify = kitAlign_t::END } );
			Box( ui, "end", KitFixed( 50.0f ) );
		}
		{
			const idKitItem row = ui.Row( { .height = KitFixed( 40.0f ),
				.align = kitAlign_t::END,
				.justify = kitAlign_t::CENTER } );
			Box( ui, "center", KitFixed( 50.0f ) );
		}
	} );

	CHECK_RECT( test.Node( "end" ), 350, 0, 50, 20 );
	CHECK_RECT( test.Node( "center" ), 175, 40, 50, 20 );
}

TEST( layout, shrink ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem row = ui.Row();
		KitLabel( ui, std::string( 40, 'a' ) ); // 320 wide
		KitLabel( ui, std::string( 20, 'b' ) ); // 160
		Box( ui, "rigid", KitFixed( 100.0f ) );
	} );

	// both give up the same part of themselves for the 180 that are missing
	const idKitTree &tree = test.ui.Tree();
	CHECK_EQ( tree[2].rect.w, 200 );
	CHECK_EQ( tree[3].rect.x, 200 );
	CHECK_EQ( tree[3].rect.w, 100 );
	CHECK_RECT( test.Node( "rigid" ), 300, 0, 100, 20 );
}

TEST( layout, growMinimum ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem row = ui.Row();
		Box( ui, "needy", KitGrow( 1.0f, 300.0f ) );
		Box( ui, "a", KitGrow() );
		Box( ui, "b", KitGrow() );
	} );

	CHECK_EQ( test.Node( "needy" ).rect.w, 300 );
	CHECK_EQ( test.Node( "a" ).rect.w, 50 );
	CHECK_EQ( test.Node( "b" ).rect.w, 50 );
}

// what is as wide as its content has room for the widest share in all
TEST( layout, sharesFitTheirContent ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem around = ui.Row();
		const idKitItem row = ui.Row();
		for ( const char *text : { "ab", "abcdefghij", "abc" } ) {
			KitLabel( ui, text, { .width = KitGrow() } );
		}
	} );

	CHECK_RECT( test.Node( "label:ab" ), 0, 0, 80, 16 );
	CHECK_RECT( test.Node( "label:abcdefghij" ), 80, 0, 80, 16 );
	CHECK_RECT( test.Node( "label:abc" ), 160, 0, 80, 16 );
}

TEST( layout, wrap ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem column = ui.Column( { .width = KitFixed( 80.0f ) } );
		KitParagraph( ui, "one two three four" );
		Box( ui, "below", KitGrow() );
	} );

	// "one two" and "three four", 16 each
	CHECK_RECT( test.Node( "below" ), 0, 32, 80, 20 );
}

TEST( layout, scaleKeepsWholePixels ) {
	uiTest_t test(
		[]( idKit &ui ) {
			const idKitItem column =
				ui.Column( { .padding = KitEdges( 1.0f ), .gap = 3.0f } );
			for ( const char *name : { "a", "b", "c" } ) {
				Box( ui, name, KitGrow(), KitFixed( 22.0f ) );
			}
		},
		1.25f );

	// 27.5 is 28 for every row, 3.75 is 4 for every gap
	CHECK_RECT( test.Node( "a" ), 1, 1, 398, 28 );
	CHECK_RECT( test.Node( "b" ), 1, 33, 398, 28 );
	CHECK_RECT( test.Node( "c" ), 1, 65, 398, 28 );
}

TEST( layout, popupFitsTheWindow ) {
	uiTest_t test( []( idKit &ui ) {
		const idKitItem column = ui.Column( { .height = KitGrow() } );
		Box( ui, "space", KitGrow(), KitGrow() );

		const idKitItem owner = ui.Open( kitRole_t::BUTTON, "owner" );
		owner->layout.height = KitFixed( 20.0f );
		{
			const idKitItem popup = ui.Open( kitRole_t::MENU, "popup" );
			popup->flags |= KIT_FLOAT;
			popup->floating.asWideAsParent = true;
			Box( ui, "content", KitFixed( 30.0f ), KitFixed( 100.0f ) );
		}
		const idKitItem popup = ui.Open( kitRole_t::MENU, "cut" );
		popup->flags |= KIT_FLOAT;
		popup->layout.scrollY = true;
		Box( ui, "long", KitFixed( 30.0f ), KitFixed( 1000.0f ) );
	} );

	// no room below, so above. A long one ends at the edge of the window
	CHECK_RECT( test.Node( "popup" ), 0, 180, 400, 100 );
	CHECK_RECT( test.Node( "cut" ), 0, 0, 30, 280 );
	CHECK_EQ( test.Node( "cut" ).content.y, 1000 );
}
