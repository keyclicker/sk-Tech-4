// SPDX-License-Identifier: GPL-3.0-or-later

#include "FakePlatform.h"

static const kitTextStyle_t STYLE = { .size = 13.0f };

TEST( utf8, decode ) {
	const std::string_view text = "aї€😀";
	size_t                 at = 0;

	CHECK_EQ( KitUtf8_Decode( text, at ), 'a' );
	CHECK_EQ( KitUtf8_Decode( text, at ), 0x457 );
	CHECK_EQ( KitUtf8_Decode( text, at ), 0x20ac );
	CHECK_EQ( KitUtf8_Decode( text, at ), 0x1f600 );
	CHECK_EQ( at, text.size() );

	std::string again;
	for ( at = 0; at < text.size(); ) {
		KitUtf8_Append( again, KitUtf8_Decode( text, at ) );
	}
	CHECK( again == text );
}

TEST( utf8, broken ) {
	// a lonely tail, one that is cut off, one that is too long, a surrogate
	for ( const std::string_view text :
		{ "\x80", "\xd1", "\xe2\x82", "\xc0\xaf", "\xed\xa0\x80", "\xff" } ) {
		size_t at = 0;
		CHECK_EQ( KitUtf8_Decode( text, at ), 0xfffd );
		CHECK_EQ( at, 1 );
	}

	// moving always comes to an end
	const std::string_view text = "a\x80\xe2\x82z";
	size_t                 at = 0;
	int                    steps = 0;
	while ( at < text.size() ) {
		at = KitUtf8_Next( text, at );
		steps++;
	}
	CHECK_EQ( steps, 5 );
	while ( at > 0 && steps > 0 ) {
		at = KitUtf8_Previous( text, at );
		steps--;
	}
	CHECK_EQ( at, 0 );
}

TEST( utf8, moving ) {
	// the accent of за́мок belongs to its letter
	const std::string_view text = "за\u0301мок, дім";

	CHECK_EQ( KitUtf8_Next( text, 0 ), 2 );
	CHECK_EQ( KitUtf8_Next( text, 2 ), 6 );
	CHECK_EQ( KitUtf8_Previous( text, 6 ), 2 );

	CHECK_EQ( KitUtf8_NextWord( text, 0 ), 12 );
	CHECK_EQ( KitUtf8_NextWord( text, 12 ), 14 );
	CHECK_EQ( KitUtf8_NextWord( text, 14 ), text.size() );
	CHECK_EQ( KitUtf8_PreviousWord( text, text.size() ), 14 );
	CHECK_EQ( KitUtf8_PreviousWord( text, 14 ), 12 );
	CHECK_EQ( KitUtf8_PreviousWord( text, 12 ), 0 );

	const kitTextRange_t word = KitUtf8_WordAt( text, 4 );
	CHECK_EQ( word.begin, 0 );
	CHECK_EQ( word.end, 12 );
}

TEST( text, wrap ) {
	idFakeText source;

	const auto lines = [&]( std::string_view text, float width ) {
		std::string joined;
		for ( const std::string_view line :
			KitText_Wrap( source, text, STYLE, width ) ) {
			joined += std::string( line ) + "|";
		}
		return joined;
	};

	CHECK( lines( "one two three", 60.0f ) == "one two|three|" );
	CHECK( lines( "one two three", 1000.0f ) == "one two three|" );
	CHECK( lines( "one\n\ntwo", 1000.0f ) == "one||two|" );
	CHECK( lines( "абвгдеж", 24.0f ) == "абв|где|ж|" );
	CHECK( lines( "a b", 0.0f ) == "a|b|" );
	CHECK( lines( "", 10.0f ) == "|" );
}

TEST( text, elide ) {
	idFakeText source;

	CHECK( KitText_Elide( source, "corridor", STYLE, 64.0f ) == "corridor" );
	CHECK( KitText_Elide( source, "corridor", STYLE, 63.0f ) == "corrid…" );
	CHECK( KitText_Elide( source, "two words", STYLE, 40.0f ) == "two…" );
	CHECK( KitText_Elide( source, "corridor", STYLE, 3.0f ) == "…" );
	CHECK( KitText_Elide( source, "", STYLE, 0.0f ).empty() );
}

TEST( text, hit ) {
	idFakeText source;

	CHECK_EQ( KitText_Hit( source, "їжак", STYLE, -5.0f ), 0 );
	CHECK_EQ( KitText_Hit( source, "їжак", STYLE, 3.0f ), 0 );
	CHECK_EQ( KitText_Hit( source, "їжак", STYLE, 5.0f ), 2 );
	CHECK_EQ( KitText_Hit( source, "їжак", STYLE, 999.0f ), 8 );
}

/*
==============================================================================

    idKitTextEdit

==============================================================================
*/

static void Key( idKitTextEdit &edit, idFakePlatform &platform, uint16_t key,
	uint8_t modifiers = 0 ) {
	edit.Handle( { .type = kitEventType_t::KEY_DOWN,
					 .key = key,
					 .modifiers = modifiers },
		platform );
}

static void Type( idKitTextEdit &edit, idFakePlatform &platform,
	std::initializer_list<const char *> pieces ) {
	for ( const char *piece : pieces ) {
		edit.Handle(
			{ .type = kitEventType_t::TEXT, .text = piece }, platform );
	}
}

TEST( edit, moving ) {
	idFakePlatform platform;
	idKitTextEdit  edit( "один два" );

	Key( edit, platform, KIT_KEY_LEFT, KIT_CTRL );
	CHECK_EQ( edit.Caret(), 9 );
	Key( edit, platform, KIT_KEY_END, KIT_SHIFT );
	CHECK( edit.SelectedText() == "два" );

	// an arrow ends the selection where it points to
	Key( edit, platform, KIT_KEY_LEFT );
	CHECK_EQ( edit.Caret(), 9 );
	CHECK( edit.SelectedText().empty() );

	Key( edit, platform, KIT_KEY_BACKSPACE, KIT_CTRL );
	CHECK( edit.Text() == "два" );
	Key( edit, platform, KIT_KEY_DELETE );
	CHECK( edit.Text() == "ва" );
}

TEST( edit, undo ) {
	idFakePlatform platform;
	idKitTextEdit  edit( "a" );

	// letters are one step, a word begins the next
	Type( edit, platform, { "b", "c", " ", "d", "e" } );
	CHECK( edit.Text() == "abc de" );
	edit.Undo();
	CHECK( edit.Text() == "abc " );
	edit.Undo();
	CHECK( edit.Text() == "abc" );
	edit.Undo();
	CHECK( edit.Text() == "a" );
	CHECK( !edit.Undo() );

	edit.Redo();
	CHECK( edit.Text() == "abc" );
	Type( edit, platform, { "x" } );
	CHECK( edit.Text() == "abcx" );
	CHECK( !edit.Redo() );
}

TEST( edit, clipboard ) {
	idFakePlatform platform;
	idKitTextEdit  edit( "steel door" );

	edit.Select( { 0, 5 } );
	Key( edit, platform, 'X', KIT_CTRL );
	CHECK( platform.clipboard == "steel" );
	CHECK( edit.Text() == " door" );

	edit.Handle(
		{ .type = kitEventType_t::PASTE, .text = "two\nlines\t\n" }, platform );
	CHECK( edit.Text() == "two lines door" );
	Key( edit, platform, 'Z', KIT_CTRL );
	CHECK( edit.Text() == " door" );

	// copying nothing keeps what is there
	Key( edit, platform, 'C', KIT_CTRL );
	CHECK( platform.clipboard == "steel" );
}

TEST( edit, composition ) {
	idFakePlatform platform;
	idKitTextEdit  edit( "ab" );
	const auto     compose = [&]( const char *text ) {
        edit.Handle(
            { .type = kitEventType_t::COMPOSE, .text = text }, platform );
	};

	edit.MoveTo( 1, false );
	compose( "に" );
	CHECK( edit.Text() == "ab" );
	CHECK( edit.Composition() == "に" );

	// the method has the keys now
	Key( edit, platform, KIT_KEY_BACKSPACE );
	CHECK( edit.Text() == "ab" );

	compose( "" );
	Type( edit, platform, { "日" } );
	CHECK( edit.Text() == "a日b" );
	CHECK( edit.Composition().empty() );
}
