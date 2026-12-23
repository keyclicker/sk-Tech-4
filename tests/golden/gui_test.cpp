#include "../../idlib/precompiled.h"

#include "../../framework/KeyInput.h"
#include "../../ui/DeviceContext.h"
#include "../../ui/Window.h"
#include "../../ui/UserInterfaceLocal.h"

#include "Golden.h"

#include <initializer_list>

/*
==============================================================================

    GUI parser, expressions and scripts, with guis/test.gui

==============================================================================
*/

static const char *variables[] = {
	"rect",
	"visible",
	"text",
	"rotate",
	"backcolor",
	"forecolor",
	"matcolor",
	"counter",
	"scale",
	"tint",
};

/*
================
Describe

The variables of some windows and the state of the gui
================
*/
static idStr Describe(
	idUserInterface *gui, std::initializer_list<const char *> windows ) {
	idWindow *desktop =
		static_cast<idUserInterfaceLocal *>( gui )->GetDesktop();
	idStr text;

	for ( const char *name : windows ) {
		drawWin_t *window = desktop->FindChildByName( name );

		if ( !window ) {
			text += va( "%s is missing\n", name );
			continue;
		}

		// windows that do nothing become simple ones
		text += va( "%s%s\n", name, window->win ? "" : " (simple)" );

		for ( const char *variable : variables ) {
			idWinVar *var = window->win
				? window->win->GetWinVarByName( variable )
				: window->simp->GetWinVarByName( variable );

			if ( var ) {
				text += va( "\t%s = %s\n", variable, var->c_str() );
			}
		}
	}

	const idDict &state = gui->State();
	text += "state\n";
	for ( int i = 0; i < state.GetNumKeyVals(); i++ ) {
		const idKeyValue *pair = state.GetKeyVal( i );
		text += va(
			"\t%s = %s\n", pair->GetKey().c_str(), pair->GetValue().c_str() );
	}

	return text;
}

/*
================
LoadGui
================
*/
static idUserInterface *LoadGui() {
	idUserInterface *gui = uiManager->FindGui( "guis/test.gui", true, true );

	gui->SetStateString( "name", "a name" );
	gui->SetStateInt( "x", 10 );
	gui->SetStateFloat( "y", 2.5f );
	gui->StateChanged( 0 );
	return gui;
}

TEST( gui, expressions ) {
	const auto all = {
		"Desktop",
		"Arithmetic",
		"State",
		"Logic",
		"Table",
		"Label",
		"Slider",
		"Clock",
		"Button",
	};
	idUserInterface *gui = LoadGui();

	gui->Redraw( 0 );
	idStr text = Describe( gui, all );

	// the registers follow the state
	gui->SetStateInt( "x", 4 );
	gui->SetStateFloat( "y", 5.0f );
	gui->SetStateString( "missing", "1" );
	gui->StateChanged( 16 );
	gui->Redraw( 16 );
	text += "\nafter a change of the state\n\n" + Describe( gui, all );

	CHECK_GOLDEN( "gui-expressions.txt", text );
}

TEST( gui, scripts ) {
	const auto       changing = { "Label", "Slider", "Clock" };
	idUserInterface *gui = LoadGui();
	idStr            text;

	gui->Activate( true, 0 );
	for ( int time = 0; time <= 1200; time += 100 ) {
		gui->Redraw( time );

		if ( time % 300 == 0 ) {
			text += va(
				"time %d\n\n%s\n", time, Describe( gui, changing ).c_str() );
		}
	}

	for ( int i = 0; i < 3; i++ ) {
		gui->HandleNamedEvent( "swap" );
		gui->Redraw( 1300 + i * 100 );
		text += va( "swap %d\n\n%s\n", i, Describe( gui, changing ).c_str() );
	}

	CHECK_GOLDEN( "gui-scripts.txt", text );
}

TEST( gui, mouse ) {
	idUserInterface *gui = LoadGui();
	idStr            text;

	gui->Activate( true, 0 );
	gui->Redraw( 0 );

	// over the button, a click, and away
	gui->SetCursor( 350, 220 );

	sysEvent_t event = {};
	event.evType = SE_MOUSE;
	event.evValue = 1;
	text += va( "move \"%s\"\n", gui->HandleEvent( &event, 16 ) );
	gui->Redraw( 16 );
	text += Describe( gui, { "Button" } );

	event = {};
	event.evType = SE_KEY;
	event.evValue = K_MOUSE1;
	event.evValue2 = 1;
	text += va( "press \"%s\"\n", gui->HandleEvent( &event, 32 ) );
	event.evValue2 = 0;
	text += va( "release \"%s\"\n", gui->HandleEvent( &event, 48 ) );

	event = {};
	event.evType = SE_MOUSE;
	event.evValue = -300;
	text += va( "move away \"%s\"\n", gui->HandleEvent( &event, 64 ) );
	gui->Redraw( 64 );
	text += Describe( gui, { "Button" } );

	CHECK_GOLDEN( "gui-mouse.txt", text );
}
