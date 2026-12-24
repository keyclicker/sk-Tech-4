#include "../../idlib/precompiled.h"

#include "../../framework/KeyInput.h"
#include "../../framework/Licensee.h"
#include "../../framework/Session_local.h"
#include "../../ui/DeviceContext.h"
#include "../../ui/Window.h"
#include "../../ui/UserInterfaceLocal.h"
#include "../../ui/GameBustOutWindow.h"

#include "Golden.h"

#include <string>

/*
==============================================================================

    Text fields, choices, lists and the arcade games, with guis/windows.gui

==============================================================================
*/

/*
================
DrawFrame

What a gui draws piles up until the end of a frame.
================
*/
static void DrawFrame( idUserInterface *gui, int time ) {
	renderSystem->BeginFrame( SCREEN_WIDTH, SCREEN_HEIGHT );
	gui->Redraw( time );
	renderSystem->EndFrame( nullptr, nullptr );
}

/*
================
LoadWindows
================
*/
static idUserInterface *LoadWindows() {
	idUserInterface *gui = uiManager->FindGui( "guis/windows.gui", true, true );

	gui->StateChanged( 0 );
	gui->Redraw( 0 );
	return gui;
}

/*
================
FindWindow
================
*/
static idWindow *FindWindow( idUserInterface *gui, const char *name ) {
	return static_cast<idUserInterfaceLocal *>( gui )
		->GetDesktop()
		->FindChildByName( name )
		.win;
}

/*
================
Variable
================
*/
static idWinVar *Variable( idWindow *window, const char *name ) {
	return window->GetWinVarByName( name );
}

/*
================
Press
================
*/
static void Press( idWindow *window, int key ) {
	bool       updateVisuals = false;
	sysEvent_t event = {};

	event.evType = SE_KEY;
	event.evValue = key;
	event.evValue2 = 1;
	window->HandleEvent( &event, &updateVisuals );
}

/*
================
Type
================
*/
static void Type( idWindow *window, const char *text ) {
	bool       updateVisuals = false;
	sysEvent_t event = {};

	event.evType = SE_CHAR;
	for ( ; *text; text++ ) {
		event.evValue = static_cast<byte>( *text );
		window->HandleEvent( &event, &updateVisuals );
	}
}

/*
================
Save
================
*/
static std::string Save( const idUserInterface *gui ) {
	idFile_Memory file( "gui" );

	gui->WriteToSaveGame( &file );
	return { file.GetDataPtr(), static_cast<size_t>( file.Length() ) };
}

/*
================
Load
================
*/
static idUserInterface *Load( const std::string &save ) {
	idFile_Memory file( "gui", save.data(), static_cast<int>( save.size() ) );
	idUserInterface *gui = LoadWindows();

	sessLocal.savegameVersion = SAVEGAME_VERSION;
	gui->ReadFromSaveGame( &file );
	CHECK_EQ( file.Tell(), file.Length() );
	return gui;
}

/*
================
CheckSave

What has been loaded is saved the same way. The first save may have a pointer
in it, which is not loaded.
================
*/
static void CheckSave( const idUserInterface *gui ) {
	const std::string first = Save( gui );
	const std::string second = Save( Load( first ) );
	const std::string third = Save( Load( second ) );

	CHECK_EQ( first.size(), second.size() );
	CHECK( second == third );
}

TEST( gui, editLine ) {
	idUserInterface *gui = LoadWindows();
	idWindow        *line = FindWindow( gui, "Line" );
	idWinVar        *text = Variable( line, "text" );

	Type( line, "0123456789" );
	CHECK_EQ( text->c_str(), "01234567" );

	Press( line, K_LEFTARROW );
	Type( line, "\b" );
	CHECK_EQ( text->c_str(), "0123457" );

	// over the first letter, as at the start of the game
	Press( line, K_HOME );
	Press( line, K_DEL );
	Type( line, "\xe9" );
	CHECK_EQ( text->c_str(),
		"\xe9"
		"23457" );

	// the text gets shorter behind the cursor
	Press( line, K_END );
	text->Set( "ab" );
	Type( line, "\b" );
	CHECK_EQ( text->c_str(), "a" );

	text->Set( "" );
	Type( line, "\bx" );
	CHECK_EQ( text->c_str(), "x" );
}

TEST( gui, editBox ) {
	idUserInterface *gui = LoadWindows();
	idWindow        *box = FindWindow( gui, "Box" );
	idWinVar        *text = Variable( box, "text" );

	// more than fits, and the end of it
	idStr words;
	while ( words.Length() < 6000 ) {
		words += "word ";
	}
	text->Set( words );
	box->GainFocus();
	gui->Redraw( 16 );

	for ( const int key : { K_DOWNARROW, K_UPARROW, K_END, K_RIGHTARROW } ) {
		Press( box, key );
	}
	Type( box, "x\b" );

	text->Set( "ab" );
	for ( const int key : { K_UPARROW, K_DOWNARROW, K_HOME, K_END } ) {
		Press( box, key );
	}
	Type( box, "c" );
	CHECK_EQ( text->c_str(), "abc" );

	// a file that is not there changes nothing, nor does a key
	idWindow *readonly = FindWindow( gui, "Readonly" );

	Press( readonly, K_RIGHTARROW );
	Type( readonly, "x" );
	Press( readonly, K_DEL );
	CHECK_EQ( Variable( readonly, "text" )->c_str(), "what the gui says" );
}

TEST( gui, choices ) {
	idUserInterface *gui = LoadWindows();

	for ( const char *name : { "NoChoices", "FewValues" } ) {
		idWindow *window = FindWindow( gui, name );

		for ( int i = 0; i < 4; i++ ) {
			Press( window, i < 2 ? K_LEFTARROW : K_RIGHTARROW );
			gui->Redraw( 16 * i );
		}
	}

	// there are three, the last one has no value of its own
	idWindow *few = FindWindow( gui, "FewValues" );
	Variable( few, "cvar" )->Set( "2" );
	gui->Redraw( 100 );
	Press( few, K_RIGHTARROW );
	CHECK_EQ( Variable( few, "cvar" )->c_str(), "three" );
}

TEST( gui, list ) {
	idUserInterface *gui = LoadWindows();
	idListGUI       *list = uiManager->AllocListGUI();
	char             text[32];

	list->Config( gui, "list" );
	for ( int i = 0; i < 40; i++ ) {
		list->Add( 100 + i, idStr( va( "item %i\tmiddle\ticon", i ) ) );
	}
	gui->Redraw( 16 );

	idWindow *window = FindWindow( gui, "List" );
	for ( int i = 0; i < 3; i++ ) {
		Press( window, K_DOWNARROW );
	}
	gui->Redraw( 32 );
	CHECK_EQ( list->GetSelection( text, sizeof( text ) ), 103 );
	CHECK_EQ( text, "item 3\tmiddle\ticon" );

	gui->SetStateInt( "list_sel_0", -5 );
	CHECK_EQ( list->GetSelection( text, sizeof( text ) ), -1 );

	uiManager->FreeListGUI( list );
}

TEST( gui, gameSSD ) {
	idUserInterface *gui = LoadWindows();
	idWindow        *space = FindWindow( gui, "Space" );
	idRandom         random( 1 );

	Variable( space, "beginLevel" )->Set( "1" );
	for ( int i = 0; i < 2000; i++ ) {
		if ( gui->State().GetInt( "player_health" ) < 50 ) {
			Variable( space, "continueGame" )->Set( "1" );
		}

		gui->SetCursor( random.RandomInt( 640 ), random.RandomInt( 480 ) );
		DrawFrame( gui, i * 16 );
		Press( space, K_MOUSE1 );

		if ( i % 500 == 499 ) {
			CheckSave( gui );
		}
	}
	CHECK( gui->State().GetInt( "player_score" ) != 0 );
}

TEST( gui, gameBustOut ) {
	idUserInterface *gui = LoadWindows();
	idWindow        *window = FindWindow( gui, "Bricks" );
	auto            *bricks = static_cast<idGameBustOutWindow *>( window );

	Variable( bricks, "onNewGame" )->Set( "1" );
	gui->Redraw( 0 );
	const int numBricks = bricks->entities.Num() - 1;

	for ( int i = 0; i < 4000; i++ ) {
		// the paddle follows the lowest ball, and misses some
		float lowest = 0;
		for ( int j = 0; j < bricks->entities.Num(); j++ ) {
			const BOEntity *ent = bricks->entities[j];

			if ( ent->materialName == "game/bustout/ball"
				&& ent->position.y > lowest ) {
				lowest = ent->position.y;
				gui->SetCursor( ent->position.x + 12 + i / 100, 400 );
			}
		}
		Press( bricks, K_MOUSE1 );
		DrawFrame( gui, i * 16 );

		if ( i % 500 == 499 ) {
			CheckSave( gui );
		}
	}
	CHECK_EQ( numBricks, 6 * 9 );
	CHECK( bricks->entities.Num() < numBricks / 2 );
}

TEST( gui, gameBearShoot ) {
	idUserInterface *gui = LoadWindows();
	idWindow        *bear = FindWindow( gui, "Bear" );

	Variable( bear, "onNewGame" )->Set( "1" );
	for ( int i = 0; i < 1000; i++ ) {
		if ( i % 200 == 10 ) {
			Variable( bear, "onNewGame" )->Set( "0" );
			Variable( bear, "onFire" )->Set( "1" );
		}
		DrawFrame( gui, i * 16 );
	}
	CheckSave( gui );
}
