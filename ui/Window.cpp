/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"

#include "DeviceContext.h"
#include "Window.h"
#include "UserInterfaceLocal.h"
#include "EditWindow.h"
#include "ChoiceWindow.h"
#include "SliderWindow.h"
#include "BindWindow.h"
#include "ListWindow.h"
#include "RenderWindow.h"
#include "MarkerWindow.h"
#include "FieldWindow.h"

#include "GameSSDWindow.h"
#include "GameBearShootWindow.h"
#include "GameBustOutWindow.h"

// The registers of the window whose expressions were evaluated last
static float           evalRegisters[MAX_EXPRESSION_REGISTERS];
static const idWindow *evalWindow = nullptr;

// Whether the event at hand has run an action already, only the innermost
// window under the cursor does.
static bool actionDownRun = false;
static bool actionUpRun = false;

idCVar idWindow::gui_debug( "gui_debug", "0", CVAR_GUI | CVAR_BOOL, "" );
idCVar idWindow::gui_edit( "gui_edit", "0", CVAR_GUI | CVAR_BOOL, "" );

extern idCVar r_skipGuiShaders; // 1 = don't render any gui elements on surfaces

// The variables that take an expression
static const idRegEntry registerVars[] = {
	{ "forecolor", idRegister::VEC4 },
	{ "hovercolor", idRegister::VEC4 },
	{ "backcolor", idRegister::VEC4 },
	{ "bordercolor", idRegister::VEC4 },
	{ "rect", idRegister::RECTANGLE },
	{ "matcolor", idRegister::VEC4 },
	{ "scale", idRegister::VEC2 },
	{ "translate", idRegister::VEC2 },
	{ "rotate", idRegister::FLOAT },
	{ "textscale", idRegister::FLOAT },
	{ "visible", idRegister::BOOL },
	{ "noevents", idRegister::BOOL },
	{ "text", idRegister::STRING },
	{ "background", idRegister::STRING },
	{ "runscript", idRegister::STRING },
	{ "varbackground", idRegister::STRING },
	{ "cvar", idRegister::STRING },
	{ "choices", idRegister::STRING },
	{ "choiceVar", idRegister::STRING },
	{ "bind", idRegister::STRING },
	{ "modelRotate", idRegister::VEC4 },
	{ "modelOrigin", idRegister::VEC4 },
	{ "lightOrigin", idRegister::VEC4 },
	{ "lightColor", idRegister::VEC4 },
	{ "viewOffset", idRegister::VEC4 },
	{ "hideCursor", idRegister::BOOL },
};

const char *idWindow::ScriptNames[] = {
	"onMouseEnter",
	"onMouseExit",
	"onAction",
	"onActivate",
	"onDeactivate",
	"onESC",
	"onEvent",
	"onTrigger",
	"onActionRelease",
	"onEnter",
	"onEnterRelease",
};

/*
================
idWindow::CommonInit
================
*/
void idWindow::CommonInit() {
	actualX = actualY = 0.0f;
	childID = 0;
	flags = 0;
	lastTimeRun = 0;
	origin.Zero();
	fontNum = 0;
	timeLine = -1;
	xOffset = yOffset = 0.0;
	cursor = 0;
	forceAspectWidth = 640;
	forceAspectHeight = 480;
	matScalex = 1;
	matScaley = 1;
	borderSize = 0;
	noTime = false;
	visible = true;
	textAlign = 0;
	textAlignx = 0;
	textAligny = 0;
	noEvents = false;
	rotate = 0;
	shear.Zero();
	textScale = 0.35f;
	backColor.Zero();
	foreColor = idVec4( 1, 1, 1, 1 );
	hoverColor = idVec4( 1, 1, 1, 1 );
	matColor = idVec4( 1, 1, 1, 1 );
	borderColor.Zero();
	background = nullptr;
	backGroundName = "";
	focusedChild = nullptr;
	captureChild = nullptr;
	overChild = nullptr;
	parent = nullptr;
	textShadow = 0;
	hover = false;

	hideCursor = false;
}

/*
================
idWindow::Size
================
*/
size_t idWindow::Size() {
	int c = children.Num();
	int sz = 0;
	for ( int i = 0; i < c; i++ ) {
		sz += children[i]->Size();
	}
	sz += sizeof( *this ) + Allocated();
	return sz;
}

/*
================
idWindow::Allocated
================
*/
size_t idWindow::Allocated() {
	size_t sz = name.Allocated() + text.Size() + backGroundName.Size();

	for ( int i = 0; i < definedVars.Num(); i++ ) {
		sz += definedVars[i]->Size();
	}
	for ( const auto &script : scripts ) {
		if ( script ) {
			sz += script->Size();
		}
	}
	for ( int i = 0; i < timeLineEvents.Num(); i++ ) {
		sz += timeLineEvents[i]->Size();
	}
	for ( int i = 0; i < namedEvents.Num(); i++ ) {
		sz += namedEvents[i]->Size();
	}
	for ( int i = 0; i < drawWindows.Num(); i++ ) {
		if ( drawWindows[i].simp ) {
			sz += drawWindows[i].simp->Size();
		}
	}

	return sz;
}

/*
================
idWindow::idWindow
================
*/
idWindow::idWindow( idDeviceContext *d, idUserInterfaceLocal *ui ) {
	dc = d;
	gui = ui;
	CommonInit();
}

/*
================
idWindow::CleanUp
================
*/
void idWindow::CleanUp() {
	for ( int i = 0; i < drawWindows.Num(); i++ ) {
		delete drawWindows[i].simp;
	}

	// ensure the register list gets cleaned up
	regList.Reset();

	// Cleanup the operations and update vars
	// (if it is not fixed, orphane register references are possible)
	ops.Clear();
	unresolvedNames.Clear();
	expressionRegisters.Clear();
	registerIsTemporary.Clear();
	updateVars.Clear();
	if ( evalWindow == this ) {
		evalWindow = nullptr;
	}

	drawWindows.Clear();
	transitions.Clear();
	children.DeleteContents( true );
	definedVars.DeleteContents( true );
	timeLineEvents.DeleteContents( true );
	namedEvents.DeleteContents( true );
	for ( auto &script : scripts ) {
		script = nullptr;
	}
	CommonInit();
}

/*
================
idWindow::~idWindow
================
*/
idWindow::~idWindow() {
	CleanUp();
}

/*
================
idWindow::SetFont
================
*/
void idWindow::SetFont() {
	dc->SetFont( fontNum );
}

/*
================
idWindow::GetMaxCharHeight
================
*/
float idWindow::GetMaxCharHeight() {
	SetFont();
	return dc->MaxCharHeight( textScale );
}

/*
================
idWindow::GetMaxCharWidth
================
*/
float idWindow::GetMaxCharWidth() {
	SetFont();
	return dc->MaxCharWidth( textScale );
}

/*
================
idWindow::Draw
================
*/
void idWindow::Draw( int time, float x, float y ) {
	if ( text.Length() == 0 ) {
		return;
	}
	if ( textShadow ) {
		idStr       shadowText = text;
		idRectangle shadowRect = textRect;

		shadowText.RemoveColors();
		shadowRect.x += textShadow;
		shadowRect.y += textShadow;

		dc->DrawText( shadowText, textScale, textAlign, colorBlack, shadowRect,
			!( flags & WIN_NOWRAP ), -1 );
	}
	dc->DrawText( text, textScale, textAlign, foreColor, textRect,
		!( flags & WIN_NOWRAP ), -1 );

	if ( gui_edit.GetBool() ) {
		dc->EnableClipping( false );
		dc->DrawText( va( "x: %i  y: %i", (int)rect.x(), (int)rect.y() ), 0.25,
			0, idDeviceContext::colorWhite,
			idRectangle( rect.x(), rect.y() - 15, 100, 20 ), false );
		dc->DrawText( va( "w: %i  h: %i", (int)rect.w(), (int)rect.h() ), 0.25,
			0, idDeviceContext::colorWhite,
			idRectangle(
				rect.x() + rect.w(), rect.w() + rect.h() + 5, 100, 20 ),
			false );
		dc->EnableClipping( true );
	}
}

/*
================
idWindow::BringToTop
================
*/
void idWindow::BringToTop( idWindow *w ) {
	if ( w && !( w->flags & WIN_MODAL ) ) {
		return;
	}

	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( children[i] == w ) {
			// this is it move from i - 1 to 0 to i to 1 then shove this one
			// into 0
			for ( int j = i + 1; j < c; j++ ) {
				children[j - 1] = children[j];
			}
			children[c - 1] = w;
			break;
		}
	}
}

/*
================
idWindow::Size
================
*/
void idWindow::Size( float x, float y, float w, float h ) {
	idRectangle rct = rect;
	rct.x = x;
	rct.y = y;
	rct.w = w;
	rct.h = h;
	rect = rct;
	CalcClientRect( 0, 0 );
}

/*
================
idWindow::MouseEnter
================
*/
void idWindow::MouseEnter() {
	if ( noEvents ) {
		return;
	}

	RunScript( ON_MOUSEENTER );
}

/*
================
idWindow::MouseExit
================
*/
void idWindow::MouseExit() {
	if ( noEvents ) {
		return;
	}

	RunScript( ON_MOUSEEXIT );
}

/*
================
idWindow::HitsChild

Whether the cursor is over a child that takes events
================
*/
bool idWindow::HitsChild( idWindow *child ) {
	return child->visible && !child->noEvents
		&& child->Contains( child->drawRect, gui->CursorX(), gui->CursorY() );
}

/*
================
idWindow::RunChildCommand

Pass on what the scripts of a child have asked for.
================
*/
void idWindow::RunChildCommand( idWindow *child ) {
	if ( child->cmd.Length() ) {
		gui->GetDesktop()->AddCommand( child->cmd );
		child->cmd = "";
	}
}

/*
================
idWindow::RouteMouseCoords
================
*/
const char *idWindow::RouteMouseCoords( float xd, float yd ) {
	if ( GetCaptureChild() ) {
		// FIXME: unkludge this whole mechanism
		return GetCaptureChild()->RouteMouseCoords( xd, yd );
	}

	if ( xd == -2000 || yd == -2000 ) {
		return "";
	}

	for ( int i = children.Num() - 1; i >= 0; i-- ) {
		idWindow *child = children[i];

		if ( !HitsChild( child ) ) {
			continue;
		}

		dc->SetCursor( child->cursor );
		child->hover = true;

		if ( overChild != child ) {
			if ( overChild ) {
				overChild->MouseExit();
				RunChildCommand( overChild );
			}
			overChild = child;
			overChild->MouseEnter();
			RunChildCommand( overChild );
		} else if ( !( child->flags & WIN_HOLDCAPTURE ) ) {
			child->RouteMouseCoords( xd, yd );
		}
		return "";
	}

	if ( overChild ) {
		overChild->MouseExit();
		RunChildCommand( overChild );
		overChild = nullptr;
	}
	return "";
}

/*
================
idWindow::Activate
================
*/
void idWindow::Activate( bool activate, idStr &act ) {
	int n = ( activate ) ? ON_ACTIVATE : ON_DEACTIVATE;

	//  make sure win vars are updated before activation
	UpdateWinVars();

	RunScript( n );
	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		children[i]->Activate( activate, act );
	}

	if ( act.Length() ) {
		act += " ; ";
	}
}

/*
================
idWindow::Trigger
================
*/
void idWindow::Trigger() {
	RunScript( ON_TRIGGER );
	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		children[i]->Trigger();
	}
	StateChanged( true );
}

/*
================
idWindow::StateChanged
================
*/
void idWindow::StateChanged( bool redraw ) {
	UpdateWinVars();

	if ( expressionRegisters.Num() && ops.Num() ) {
		EvalRegs();
	}

	int c = drawWindows.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( drawWindows[i].win ) {
			drawWindows[i].win->StateChanged( redraw );
		} else {
			drawWindows[i].simp->StateChanged( redraw );
		}
	}

	if ( redraw ) {
		if ( flags & WIN_DESKTOP ) {
			Redraw( 0.0f, 0.0f );
		}
		if ( background && background->CinematicLength() ) {
			background->UpdateCinematic( gui->GetTime() );
		}
	}
}

/*
================
idWindow::SetCapture
================
*/
idWindow *idWindow::SetCapture( idWindow *w ) {
	// only one child can have the focus

	idWindow *last = nullptr;
	int       c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( children[i]->flags & WIN_CAPTURE ) {
			last = children[i];
			// last->flags &= ~WIN_CAPTURE;
			last->LoseCapture();
			break;
		}
	}

	w->flags |= WIN_CAPTURE;
	w->GainCapture();
	gui->GetDesktop()->captureChild = w;
	return last;
}

/*
================
idWindow::AddUpdateVar
================
*/
void idWindow::AddUpdateVar( idWinVar *var ) {
	updateVars.AddUnique( var );
}

/*
================
idWindow::UpdateWinVars
================
*/
void idWindow::UpdateWinVars() {
	int c = updateVars.Num();
	for ( int i = 0; i < c; i++ ) {
		updateVars[i]->Update();
	}
}

/*
================
idWindow::RunTimeEvents
================
*/
bool idWindow::RunTimeEvents( int time ) {
	if ( time - lastTimeRun < USERCMD_MSEC ) {
		// common->Printf("Skipping gui time events at %i\n", time);
		return false;
	}

	lastTimeRun = time;

	UpdateWinVars();

	if ( expressionRegisters.Num() && ops.Num() ) {
		EvalRegs();
	}

	if ( flags & WIN_INTRANSITION ) {
		Transition();
	}

	Time();

	// renamed ON_EVENT to ON_FRAME
	RunScript( ON_FRAME );

	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		children[i]->RunTimeEvents( time );
	}

	return true;
}

/*
================
idWindow::RunNamedEvent
================
*/
void idWindow::RunNamedEvent( const char *eventName ) {
	int i;
	int c;

	// Find and run the event
	c = namedEvents.Num();
	for ( i = 0; i < c; i++ ) {
		if ( namedEvents[i]->mName.Icmp( eventName ) ) {
			continue;
		}

		UpdateWinVars();

		// Make sure we got all the current values for stuff
		if ( expressionRegisters.Num() && ops.Num() ) {
			EvalRegs( -1, true );
		}

		RunScriptList( &namedEvents[i]->mEvent );

		break;
	}

	// Run the event in all the children as well
	c = children.Num();
	for ( i = 0; i < c; i++ ) {
		children[i]->RunNamedEvent( eventName );
	}
}

/*
================
idWindow::Contains
================
*/
bool idWindow::Contains( const idRectangle &sr, float x, float y ) {
	idRectangle r = sr;
	r.x += actualX - drawRect.x;
	r.y += actualY - drawRect.y;
	return r.Contains( x, y );
}

/*
================
idWindow::Contains
================
*/
bool idWindow::Contains( float x, float y ) {
	idRectangle r = drawRect;
	r.x = actualX;
	r.y = actualY;
	return r.Contains( x, y );
}

/*
================
idWindow::AddCommand
================
*/
void idWindow::AddCommand( const char *_cmd ) {
	idStr str = cmd;
	if ( str.Length() ) {
		str += " ; ";
		str += _cmd;
	} else {
		str = _cmd;
	}
	cmd = str;
}

/*
================
idWindow::ReleaseCapture
================
*/
bool idWindow::ReleaseCapture() {
	if ( !GetCaptureChild() ) {
		return false;
	}

	GetCaptureChild()->LoseCapture();
	gui->GetDesktop()->captureChild = nullptr;
	return true;
}

/*
================
idWindow::SendToFocusedChild

Returns the command of the child, or null if it has none.
================
*/
const char *idWindow::SendToFocusedChild(
	const sysEvent_t *event, bool *updateVisuals ) {
	if ( GetFocusedChild() ) {
		const char *childRet =
			GetFocusedChild()->HandleEvent( event, updateVisuals );
		if ( childRet && *childRet ) {
			return childRet;
		}
	}
	return nullptr;
}

/*
================
idWindow::HandleMouse1

These return what HandleEvent() has to, or null to go on with the event.
================
*/
const char *idWindow::HandleMouse1(
	const sysEvent_t *event, bool *updateVisuals ) {
	const bool down = event->evValue2 != 0;

	if ( !down && ReleaseCapture() ) {
		return "";
	}

	for ( int i = children.Num() - 1; i >= 0; i-- ) {
		idWindow *child = children[i];

		if ( !HitsChild( child ) ) {
			continue;
		}

		if ( down ) {
			BringToTop( child );
			SetFocus( child );
			if ( child->flags & WIN_HOLDCAPTURE ) {
				SetCapture( child );
			}
		}

		if ( child->Contains(
				 child->clientRect, gui->CursorX(), gui->CursorY() ) ) {
			SetFocus( child );
			const char *childRet = child->HandleEvent( event, updateVisuals );
			if ( childRet && *childRet ) {
				return childRet;
			}
			if ( child->flags & WIN_MODAL ) {
				return "";
			}
		} else if ( down ) {
			// on the border
			SetFocus( child );
			if ( ( child->flags & WIN_MOVABLE ) || gui_edit.GetBool() ) {
				SetCapture( child );
			}
			return "";
		}
	}

	if ( down && !actionDownRun ) {
		actionDownRun = RunScript( ON_ACTION );
	} else if ( !actionUpRun ) {
		actionUpRun = RunScript( ON_ACTIONRELEASE );
	}
	return nullptr;
}

/*
================
idWindow::HandleMouse2
================
*/
const char *idWindow::HandleMouse2(
	const sysEvent_t *event, bool *updateVisuals ) {
	const bool down = event->evValue2 != 0;

	if ( !down && ReleaseCapture() ) {
		return "";
	}

	for ( int i = children.Num() - 1; i >= 0; i-- ) {
		idWindow *child = children[i];

		if ( !HitsChild( child ) ) {
			continue;
		}

		if ( down ) {
			BringToTop( child );
			SetFocus( child );
		}

		if ( child->Contains(
				 child->clientRect, gui->CursorX(), gui->CursorY() )
			|| GetCaptureChild() == child ) {
			if ( child->flags
				& ( gui_edit.GetBool() ? WIN_SELECTED : WIN_MOVABLE ) ) {
				SetCapture( child );
			}

			const char *childRet = child->HandleEvent( event, updateVisuals );
			if ( childRet && *childRet ) {
				return childRet;
			}
			if ( child->flags & WIN_MODAL ) {
				return "";
			}
		}
	}
	return nullptr;
}

/*
================
idWindow::HandleMouse3
================
*/
const char *idWindow::HandleMouse3( const sysEvent_t *event ) {
	if ( !gui_edit.GetBool() || !event->evValue2 ) {
		return nullptr;
	}

	for ( int i = 0; i < children.Num(); i++ ) {
		idWindow *child = children[i];

		if ( child->drawRect.Contains( gui->CursorX(), gui->CursorY() ) ) {
			child->flags ^= WIN_SELECTED;
			if ( child->flags & WIN_SELECTED ) {
				flags &= ~WIN_SELECTED;
				return "childsel";
			}
		}
	}
	return nullptr;
}

/*
================
idWindow::MoveFocus

Focus the next window that can have it, or the previous one.
================
*/
void idWindow::MoveFocus( int direction ) {
	idWindow *currentFocus = GetFocusedChild();
	idWindow *child = currentFocus;
	idWindow *owner = child->GetParent();

	while ( owner ) {
		bool foundFocus = false;
		bool recurse = false;
		int  index = 0;

		if ( child ) {
			index = owner->GetChildIndex( child ) + direction;
		} else if ( direction < 0 ) {
			index = owner->GetChildCount() - 1;
		}

		while ( index < owner->GetChildCount() && index >= 0 ) {
			idWindow *testWindow = owner->GetChild( index );

			if ( testWindow == currentFocus ) {
				// we managed to wrap around and get back to our starting
				// window
				foundFocus = true;
				break;
			}
			if ( testWindow && !testWindow->noEvents && testWindow->visible ) {
				if ( testWindow->flags & WIN_CANFOCUS ) {
					SetFocus( testWindow );
					foundFocus = true;
					break;
				} else if ( testWindow->GetChildCount() > 0 ) {
					owner = testWindow;
					child = nullptr;
					recurse = true;
					break;
				}
			}
			index += direction;
		}

		if ( foundFocus ) {
			// We found a child to focus on
			break;
		} else if ( recurse ) {
			// We found a child with children
			continue;
		}

		// We didn't find anything, so go back up to our parent
		child = owner;
		owner = child->GetParent();
		if ( owner == gui->GetDesktop() ) {
			// We got back to the desktop, so wrap around but don't actually
			// go to the desktop
			owner = nullptr;
			child = nullptr;
		}
	}
}

/*
================
idWindow::HandleKey
================
*/
const char *idWindow::HandleKey(
	const sysEvent_t *event, bool *updateVisuals ) {
	const int  key = event->evValue;
	const bool down = event->evValue2 != 0;

	if ( key == K_MOUSE1 ) {
		return HandleMouse1( event, updateVisuals );
	}
	if ( key == K_MOUSE2 ) {
		return HandleMouse2( event, updateVisuals );
	}
	if ( key == K_MOUSE3 ) {
		return HandleMouse3( event );
	}

	const char *childRet = SendToFocusedChild( event, updateVisuals );
	if ( childRet ) {
		return childRet;
	}

	// what the focused window has left alone
	if ( key == K_TAB && down ) {
		if ( GetFocusedChild() ) {
			MoveFocus( idKeyInput::IsDown( K_SHIFT ) ? -1 : 1 );
		}
	} else if ( key == K_ESCAPE && down ) {
		RunScript( ON_ESC );
	} else if ( key == K_ENTER && ( flags & WIN_WANTENTER ) ) {
		RunScript( down ? ON_ACTION : ON_ACTIONRELEASE );
	}
	return nullptr;
}

/*
================
idWindow::HandleEvent
================
*/
const char *idWindow::HandleEvent(
	const sysEvent_t *event, bool *updateVisuals ) {
	cmd = "";

	if ( flags & WIN_DESKTOP ) {
		actionDownRun = false;
		actionUpRun = false;
		if ( expressionRegisters.Num() && ops.Num() ) {
			EvalRegs();
		}
		RunTimeEvents( gui->GetTime() );
		CalcRects( 0, 0 );
		dc->SetCursor( idDeviceContext::CURSOR_ARROW );
	}

	if ( visible && !noEvents ) {
		const char *ret = nullptr;

		if ( event->evType == SE_KEY ) {
			EvalRegs( -1, true );
			if ( updateVisuals ) {
				*updateVisuals = true;
			}
			ret = HandleKey( event, updateVisuals );
		} else if ( event->evType == SE_MOUSE ) {
			if ( updateVisuals ) {
				*updateVisuals = true;
			}
			const char *mouseRet =
				RouteMouseCoords( event->evValue, event->evValue2 );
			if ( mouseRet && *mouseRet ) {
				ret = mouseRet;
			}
		} else if ( event->evType == SE_CHAR ) {
			ret = SendToFocusedChild( event, updateVisuals );
		}

		if ( ret ) {
			return ret;
		}
	}

	gui->GetReturnCmd() = cmd;
	if ( gui->GetPendingCmd().Length() ) {
		gui->GetReturnCmd() += " ; ";
		gui->GetReturnCmd() += gui->GetPendingCmd();
		gui->GetPendingCmd().Clear();
	}
	cmd = "";
	return gui->GetReturnCmd();
}

/*
================
idWindow::DebugDraw
================
*/
void idWindow::DebugDraw( int time, float x, float y ) {
	if ( !dc ) {
		return;
	}

	dc->EnableClipping( false );
	if ( gui_debug.GetInteger() == 1 ) {
		dc->DrawRect( drawRect.x, drawRect.y, drawRect.w, drawRect.h, 1,
			idDeviceContext::colorRed );
	} else if ( gui_debug.GetInteger() == 2 ) {
		idStr info;

		if ( text.Length() ) {
			info = text.c_str();
			info += "\n";
		}
		info += va( "Rect: %0.1f, %0.1f, %0.1f, %0.1f\n", rect.x(), rect.y(),
			rect.w(), rect.h() );
		info += va( "Draw Rect: %0.1f, %0.1f, %0.1f, %0.1f\n", drawRect.x,
			drawRect.y, drawRect.w, drawRect.h );
		info += va( "Client Rect: %0.1f, %0.1f, %0.1f, %0.1f\n", clientRect.x,
			clientRect.y, clientRect.w, clientRect.h );
		info += va( "Cursor: %0.1f : %0.1f\n", gui->CursorX(), gui->CursorY() );

		dc->DrawText( info, textScale, textAlign, foreColor, textRect, true );
	}
	dc->EnableClipping( true );
}

/*
================
idWindow::Transition
================
*/
void idWindow::Transition() {
	const int time = gui->GetTime();
	bool      clear = true;

	for ( int i = 0; i < transitions.Num(); i++ ) {
		idTransitionData &trans = transitions[i];
		const bool        done = trans.interp.IsDone( time );
		const idVec4      value = done ? trans.interp.GetEndValue()
									   : trans.interp.GetCurrentValue( time );

		if ( auto *vec4 = dynamic_cast<idWinVec4 *>( trans.data ) ) {
			*vec4 = value;
		} else if ( auto *val = dynamic_cast<idWinFloat *>( trans.data ) ) {
			*val = value.x;
		} else if ( auto *r = dynamic_cast<idWinRectangle *>( trans.data ) ) {
			*r = value;
		}

		clear &= done;
	}

	if ( clear ) {
		transitions.SetNum( 0, false );
		flags &= ~WIN_INTRANSITION;
	}
}

/*
================
idWindow::Time
================
*/
void idWindow::Time() {
	if ( noTime ) {
		return;
	}

	if ( timeLine == -1 ) {
		timeLine = gui->GetTime();
	}

	cmd = "";

	int c = timeLineEvents.Num();
	if ( c > 0 ) {
		for ( int i = 0; i < c; i++ ) {
			if ( timeLineEvents[i]->pending
				&& gui->GetTime() - timeLine >= timeLineEvents[i]->time ) {
				timeLineEvents[i]->pending = false;
				RunScriptList( &timeLineEvents[i]->event );
			}
		}
	}
	if ( gui->Active() ) {
		gui->GetPendingCmd() += cmd;
	}
}

/*
================
idWindow::EvalRegs

Evaluate the expressions and set the variables they are for. Returns the
register "test", for which the last evaluation is good enough unless forced.
================
*/
float idWindow::EvalRegs( int test, bool force ) {
	const bool isRegister = test >= 0 && test < MAX_EXPRESSION_REGISTERS;

	if ( !force && isRegister && evalWindow == this ) {
		return evalRegisters[test];
	}

	evalWindow = this;

	if ( expressionRegisters.Num() ) {
		regList.SetToRegs( evalRegisters );
		EvaluateRegisters( evalRegisters );
		regList.GetFromRegs( evalRegisters );
	}

	return isRegister ? evalRegisters[test] : 0.0f;
}

/*
================
idWindow::DrawBackground
================
*/
void idWindow::DrawBackground( const idRectangle &drawRect ) {
	if ( backColor.w() ) {
		dc->DrawFilledRect(
			drawRect.x, drawRect.y, drawRect.w, drawRect.h, backColor );
	}

	if ( background && matColor.w() ) {
		float scalex, scaley;
		if ( flags & WIN_NATURALMAT ) {
			scalex = drawRect.w / background->GetImageWidth();
			scaley = drawRect.h / background->GetImageHeight();
		} else {
			scalex = matScalex;
			scaley = matScaley;
		}
		dc->DrawMaterial( drawRect.x, drawRect.y, drawRect.w, drawRect.h,
			background, matColor, scalex, scaley );
	}
}

/*
================
idWindow::DrawBorderAndCaption
================
*/
void idWindow::DrawBorderAndCaption( const idRectangle &drawRect ) {
	if ( flags & WIN_BORDER && borderSize && borderColor.w() ) {
		dc->DrawRect( drawRect.x, drawRect.y, drawRect.w, drawRect.h,
			borderSize, borderColor );
	}
}

/*
================
idWindow::SetupTransforms
================
*/
void idWindow::SetupTransforms( float x, float y ) {
	const idVec3 org( origin.x + x, origin.y + y, 0 );
	idMat3       trans = mat3_identity;

	if ( rotate ) {
		trans = idRotation( org, idVec3( 0, 0, 1 ), rotate ).ToMat3();
	}

	if ( shear.x || shear.y ) {
		idMat3 smat = mat3_identity;
		smat[0][1] = shear.x;
		smat[1][0] = shear.y;
		trans *= smat;
	}

	if ( !trans.IsIdentity() ) {
		dc->SetTransformInfo( org, trans );
	}
}

/*
================
idWindow::CalcRects
================
*/
void idWindow::CalcRects( float x, float y ) {
	CalcClientRect( 0, 0 );
	drawRect.Offset( x, y );
	clientRect.Offset( x, y );
	actualX = drawRect.x;
	actualY = drawRect.y;
	int c = drawWindows.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( drawWindows[i].win ) {
			drawWindows[i].win->CalcRects(
				clientRect.x + xOffset, clientRect.y + yOffset );
		}
	}
	drawRect.Offset( -x, -y );
	clientRect.Offset( -x, -y );
}

/*
================
idWindow::Redraw
================
*/
void idWindow::Redraw( float x, float y ) {
	idStr str;

	if ( r_skipGuiShaders.GetInteger() == 1 || dc == nullptr ) {
		return;
	}

	int time = gui->GetTime();

	if ( flags & WIN_DESKTOP && r_skipGuiShaders.GetInteger() != 3 ) {
		RunTimeEvents( time );
	}

	if ( r_skipGuiShaders.GetInteger() == 2 ) {
		return;
	}

	if ( flags & WIN_SHOWTIME ) {
		dc->DrawText(
			va( " %0.1f seconds\n%s", (float)( time - timeLine ) / 1000,
				gui->State().GetString( "name" ) ),
			0.35f, 0, idDeviceContext::colorWhite,
			idRectangle( 100, 0, 80, 80 ), false );
	}

	if ( flags & WIN_SHOWCOORDS ) {
		dc->EnableClipping( false );
		sprintf( str, "x: %i y: %i  cursorx: %i cursory: %i", (int)rect.x(),
			(int)rect.y(), (int)gui->CursorX(), (int)gui->CursorY() );
		dc->DrawText( str, 0.25f, 0, idDeviceContext::colorWhite,
			idRectangle( 0, 0, 100, 20 ), false );
		dc->EnableClipping( true );
	}

	if ( !visible ) {
		return;
	}

	CalcClientRect( 0, 0 );

	SetFont();
	// if (flags & WIN_DESKTOP) {
	//  see if this window forces a new aspect ratio
	dc->SetSize( forceAspectWidth, forceAspectHeight );
	//}

	// FIXME: go to screen coord tracking
	drawRect.Offset( x, y );
	clientRect.Offset( x, y );
	textRect.Offset( x, y );
	actualX = drawRect.x;
	actualY = drawRect.y;

	idVec3 oldOrg;
	idMat3 oldTrans;

	dc->GetTransformInfo( oldOrg, oldTrans );

	SetupTransforms( x, y );
	DrawBackground( drawRect );
	DrawBorderAndCaption( drawRect );

	if ( !( flags & WIN_NOCLIP ) ) {
		dc->PushClipRect( clientRect );
	}

	if ( r_skipGuiShaders.GetInteger() < 5 ) {
		Draw( time, x, y );
	}

	if ( gui_debug.GetInteger() ) {
		DebugDraw( time, x, y );
	}

	int c = drawWindows.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( drawWindows[i].win ) {
			drawWindows[i].win->Redraw(
				clientRect.x + xOffset, clientRect.y + yOffset );
		} else {
			drawWindows[i].simp->Redraw(
				clientRect.x + xOffset, clientRect.y + yOffset );
		}
	}

	// Put transforms back to what they were before the children were processed
	dc->SetTransformInfo( oldOrg, oldTrans );

	if ( !( flags & WIN_NOCLIP ) ) {
		dc->PopClipRect();
	}

	if ( gui_edit.GetBool()
		|| ( flags & WIN_DESKTOP && !( flags & WIN_NOCURSOR ) && !hideCursor
			&& ( gui->Active() || ( flags & WIN_MENUGUI ) ) ) ) {
		dc->SetTransformInfo( vec3_origin, mat3_identity );
		gui->DrawCursor();
	}

	if ( gui_debug.GetInteger() && flags & WIN_DESKTOP ) {
		dc->EnableClipping( false );
		sprintf( str, "x: %1.f y: %1.f", gui->CursorX(), gui->CursorY() );
		dc->DrawText( str, 0.25, 0, idDeviceContext::colorWhite,
			idRectangle( 0, 0, 100, 20 ), false );
		dc->DrawText( gui->GetSourceFile(), 0.25, 0,
			idDeviceContext::colorWhite, idRectangle( 0, 20, 300, 20 ), false );
		dc->EnableClipping( true );
	}

	drawRect.Offset( -x, -y );
	clientRect.Offset( -x, -y );
	textRect.Offset( -x, -y );
}

/*
================
idWindow::SetDC
================
*/
void idWindow::SetDC( idDeviceContext *d ) {
	dc = d;
	// if (flags & WIN_DESKTOP) {
	dc->SetSize( forceAspectWidth, forceAspectHeight );
	//}
	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		children[i]->SetDC( d );
	}
}

/*
================
idWindow::CalcClientRect
================
*/
void idWindow::CalcClientRect( float xofs, float yofs ) {
	drawRect = rect;

	if ( flags & WIN_INVERTRECT ) {
		drawRect.x = rect.x() - rect.w();
		drawRect.y = rect.y() - rect.h();
	}

	if ( flags & ( WIN_HCENTER | WIN_VCENTER ) && parent ) {
		// in this case treat xofs and yofs as absolute top left coords
		// and ignore the original positioning
		if ( flags & WIN_HCENTER ) {
			drawRect.x = ( parent->rect.w() - rect.w() ) / 2;
		} else {
			drawRect.y = ( parent->rect.h() - rect.h() ) / 2;
		}
	}

	drawRect.x += xofs;
	drawRect.y += yofs;

	clientRect = drawRect;
	if ( rect.h() > 0.0 && rect.w() > 0.0 ) {
		if ( flags & WIN_BORDER && borderSize != 0.0 ) {
			clientRect.x += borderSize;
			clientRect.y += borderSize;
			clientRect.w -= borderSize;
			clientRect.h -= borderSize;
		}

		textRect = clientRect;
		textRect.x += 2.0;
		textRect.w -= 2.0;
		textRect.y += 2.0;
		textRect.h -= 2.0;

		textRect.x += textAlignx;
		textRect.y += textAligny;
	}
	origin.Set( rect.x() + ( rect.w() / 2 ), rect.y() + ( rect.h() / 2 ) );
}

/*
================
idWindow::SetupBackground
================
*/
void idWindow::SetupBackground() {
	if ( backGroundName.Length() ) {
		background = declManager->FindMaterial( backGroundName );
		background->SetImageClassifications( 1 ); // just for resource tracking
		if ( !background->TestMaterialFlag( MF_DEFAULTED ) ) {
			background->SetSort( SS_GUI );
		}
	}
	backGroundName.SetMaterialPtr( &background );
}

/*
================
idWindow::SetupFromState
================
*/
void idWindow::SetupFromState() {
	background = nullptr;

	SetupBackground();

	if ( borderSize ) {
		flags |= WIN_BORDER;
	}

	if ( regList.FindReg( "rotate" ) || regList.FindReg( "shear" ) ) {
		flags |= WIN_TRANSFORM;
	}

	CalcClientRect( 0, 0 );
	if ( scripts[ON_ACTION] ) {
		cursor = idDeviceContext::CURSOR_HAND;
		flags |= WIN_CANFOCUS;
	}
}

/*
================
idWindow::GainFocus
================
*/
void idWindow::GainFocus() {}

/*
================
idWindow::LoseFocus
================
*/
void idWindow::LoseFocus() {}

/*
================
idWindow::GainCapture
================
*/
void idWindow::GainCapture() {}

/*
================
idWindow::LoseCapture
================
*/
void idWindow::LoseCapture() {
	flags &= ~WIN_CAPTURE;
}

/*
================
idWindow::SetFlag
================
*/
void idWindow::SetFlag( unsigned int f ) {
	flags |= f;
}

/*
================
idWindow::ClearFlag
================
*/
void idWindow::ClearFlag( unsigned int f ) {
	flags &= ~f;
}

/*
================
idWindow::SetParent
================
*/
void idWindow::SetParent( idWindow *w ) {
	parent = w;
}

/*
================
idWindow::GetCaptureChild
================
*/
idWindow *idWindow::GetCaptureChild() {
	if ( flags & WIN_DESKTOP ) {
		return gui->GetDesktop()->captureChild;
	}
	return nullptr;
}

/*
================
idWindow::GetFocusedChild
================
*/
idWindow *idWindow::GetFocusedChild() {
	if ( flags & WIN_DESKTOP ) {
		return gui->GetDesktop()->focusedChild;
	}
	return nullptr;
}

/*
================
idWindow::SetFocus
================
*/
idWindow *idWindow::SetFocus( idWindow *w, bool scripts ) {
	// only one child can have the focus
	idWindow *lastFocus = nullptr;
	if ( w->flags & WIN_CANFOCUS ) {
		lastFocus = gui->GetDesktop()->focusedChild;
		if ( lastFocus ) {
			lastFocus->flags &= ~WIN_FOCUS;
			lastFocus->LoseFocus();
		}

		//  call on lose focus
		if ( scripts && lastFocus ) {
			// calling this broke all sorts of guis
			// lastFocus->RunScript(ON_MOUSEEXIT);
		}
		//  call on gain focus
		if ( scripts && w ) {
			// calling this broke all sorts of guis
			// w->RunScript(ON_MOUSEENTER);
		}

		w->flags |= WIN_FOCUS;
		w->GainFocus();
		gui->GetDesktop()->focusedChild = w;
	}

	return lastFocus;
}

/*
================
idWindow::ParseScript

Scripts are commands with a ; behind them between { and }, or conditions with
more of them. "elseBlock" is for what comes after an else, which can also be
one more condition.
================
*/
bool idWindow::ParseScript(
	idParser *src, idGuiScriptList &list, bool elseBlock ) {
	bool ifElseBlock = false;

	idToken token;

	if ( elseBlock ) {
		src->ReadToken( &token );
		ifElseBlock = token.Icmp( "if" ) == 0;
		src->UnreadToken( &token );
	}
	if ( !ifElseBlock && !src->ExpectTokenString( "{" ) ) {
		return false;
	}

	while ( true ) {
		if ( !src->ReadToken( &token ) ) {
			src->Error( "Unexpected end of file" );
			return false;
		}

		if ( token == "}" ) {
			return true;
		}

		// empty { } is not allowed
		if ( token == "{" ) {
			src->UnreadToken( &token );
			src->Error( "Unexpected {" );
			return false;
		}

		auto gs = std::make_unique<idGuiScript>();

		if ( token.Icmp( "if" ) != 0 ) {
			src->UnreadToken( &token );
			gs->Parse( src );
			list.Append( std::move( gs ) );
			continue;
		}

		gs->conditionReg = ParseExpression( src );
		gs->ifList = std::make_unique<idGuiScriptList>();
		ParseScript( src, *gs->ifList );

		if ( src->ReadToken( &token ) ) {
			if ( token == "else" ) {
				gs->elseList = std::make_unique<idGuiScriptList>();
				ParseScript( src, *gs->elseList, true );
			} else {
				src->UnreadToken( &token );
			}
		}

		list.Append( std::move( gs ) );

		// if we are parsing an else if then return out so
		// the initial "if" parser can handle the rest of the tokens
		if ( ifElseBlock ) {
			return true;
		}
	}
}

/*
================
idWindow::ParseScriptEntry
================
*/
bool idWindow::ParseScriptEntry( const char *name, idParser *src ) {
	for ( int i = 0; i < SCRIPT_COUNT; i++ ) {
		if ( idStr::Icmp( name, ScriptNames[i] ) == 0 ) {
			scripts[i] = std::make_unique<idGuiScriptList>();
			return ParseScript( src, *scripts[i] );
		}
	}
	return false;
}

/*
================
idWindow::DisableRegister
================
*/
void idWindow::DisableRegister( const char *_name ) {
	idRegister *reg = RegList()->FindReg( _name );
	if ( reg ) {
		reg->Enable( false );
	}
}

/*
================
idWindow::PostParse
================
*/
void idWindow::PostParse() {}

/*
================
idWindow::GetTransitionVar
================
*/
idWinVar *idWindow::GetTransitionVar( int index ) {
	switch ( index ) {
		case TRANSITION_RECT: return &rect;
		case TRANSITION_BACKCOLOR: return &backColor;
		case TRANSITION_MATCOLOR: return &matColor;
		case TRANSITION_FORECOLOR: return &foreColor;
		case TRANSITION_HOVERCOLOR: return &hoverColor;
		case TRANSITION_BORDERCOLOR: return &borderColor;
		case TRANSITION_TEXTSCALE: return &textScale;
		case TRANSITION_ROTATE: return &rotate;
		default: break;
	}

	index -= TRANSITION_DEFINED;
	if ( index >= 0 && index < definedVars.Num() ) {
		return definedVars[index];
	}
	return nullptr;
}

/*
================
idWindow::FindTransitionVar

Find a variable of this window or one below it. Returns its number, or
TRANSITION_NONE.
================
*/
int idWindow::FindTransitionVar( const idWinVar *var, drawWin_t &owner ) {
	for ( int i = 0; i < TRANSITION_DEFINED + definedVars.Num(); i++ ) {
		if ( GetTransitionVar( i ) == var ) {
			owner = { this, nullptr };
			return i;
		}
	}

	for ( int i = 0; i < drawWindows.Num(); i++ ) {
		idSimpleWindow *simple = drawWindows[i].simp;

		if ( !simple ) {
			const int index =
				drawWindows[i].win->FindTransitionVar( var, owner );
			if ( index != TRANSITION_NONE ) {
				return index;
			}
			continue;
		}

		for ( int j = 0; j < TRANSITION_DEFINED; j++ ) {
			if ( simple->GetTransitionVar( j ) == var ) {
				owner = { nullptr, simple };
				return j;
			}
		}
	}
	return TRANSITION_NONE;
}

/*
================
idWindow::GetWinVarByName

A variable of this window, one of the state of the gui, or with "fixup"
"window::variable" of any window. The register of the variable goes off with
"fixup": a script or an expression is after it.
================
*/
idWinVar *idWindow::GetWinVarByName(
	const char *_name, bool fixup, drawWin_t *owner ) {
	const struct {
		const char *name;
		idWinVar   *var;
	} vars[] = {
		{ "notime", &noTime },
		{ "background", &backGroundName },
		{ "backGroundName", &backGroundName },
		{ "visible", &visible },
		{ "rect", &rect },
		{ "backColor", &backColor },
		{ "matColor", &matColor },
		{ "foreColor", &foreColor },
		{ "hoverColor", &hoverColor },
		{ "borderColor", &borderColor },
		{ "textScale", &textScale },
		{ "rotate", &rotate },
		{ "noEvents", &noEvents },
		{ "text", &text },
		{ "hidecursor", &hideCursor },
	};
	idWinVar *retVar = nullptr;

	if ( owner ) {
		*owner = {};
	}

	for ( const auto &entry : vars ) {
		if ( idStr::Icmp( _name, entry.name ) == 0 ) {
			retVar = entry.var;
			break;
		}
	}
	for ( int i = 0; i < definedVars.Num(); i++ ) {
		if ( idStr::Icmp( _name, definedVars[i]->GetName() ) == 0 ) {
			retVar = definedVars[i];
			break;
		}
	}

	if ( retVar ) {
		if ( fixup && *_name != '$' ) {
			DisableRegister( _name );
		}
		if ( owner && parent ) {
			*owner = parent->FindChildByName( name );
		}
		return retVar;
	}

	const idStr key = _name;

	if ( key.Length() > VAR_GUIPREFIX_LEN && key.Find( VAR_GUIPREFIX ) >= 0 ) {
		idWinVar *var = new idWinStr;
		var->Init( _name, this );
		definedVars.Append( var );
		return var;
	}

	const int separator = fixup ? key.Find( "::" ) : -1;
	if ( separator <= 0 ) {
		return nullptr;
	}

	const idStr     var = key.Right( key.Length() - separator - 2 );
	const drawWin_t win =
		gui->GetDesktop()->FindChildByName( key.Left( separator ) );

	if ( win.win ) {
		return win.win->GetWinVarByName( var, false, owner );
	}
	if ( owner ) {
		*owner = win;
	}
	return win.GetWinVarByName( var );
}

/*
================
idWindow::ParseString
================
*/
void idWindow::ParseString( idParser *src, idStr &out ) {
	idToken tok;
	if ( src->ReadToken( &tok ) ) {
		out = tok;
	}
}

/*
================
idWindow::ParseVec4
================
*/
void idWindow::ParseVec4( idParser *src, idVec4 &out ) {
	idToken tok;
	src->ReadToken( &tok );
	out.x = atof( tok );
	src->ExpectTokenString( "," );
	src->ReadToken( &tok );
	out.y = atof( tok );
	src->ExpectTokenString( "," );
	src->ReadToken( &tok );
	out.z = atof( tok );
	src->ExpectTokenString( "," );
	src->ReadToken( &tok );
	out.w = atof( tok );
}

/*
================
idWindow::ParseInternalVar
================
*/
bool idWindow::ParseInternalVar( const char *_name, idParser *src ) {
	if ( idStr::Icmp( _name, "showtime" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_SHOWTIME;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "showcoords" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_SHOWCOORDS;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "forceaspectwidth" ) == 0 ) {
		forceAspectWidth = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "forceaspectheight" ) == 0 ) {
		forceAspectHeight = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "matscalex" ) == 0 ) {
		matScalex = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "matscaley" ) == 0 ) {
		matScaley = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "bordersize" ) == 0 ) {
		borderSize = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "nowrap" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_NOWRAP;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "shadow" ) == 0 ) {
		textShadow = src->ParseInt();
		return true;
	}
	if ( idStr::Icmp( _name, "textalign" ) == 0 ) {
		textAlign = src->ParseInt();
		return true;
	}
	if ( idStr::Icmp( _name, "textalignx" ) == 0 ) {
		textAlignx = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "textaligny" ) == 0 ) {
		textAligny = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "shear" ) == 0 ) {
		shear.x = src->ParseFloat();
		idToken tok;
		src->ReadToken( &tok );
		if ( tok.Icmp( "," ) ) {
			src->Error( "Expected comma in shear definiation" );
			return false;
		}
		shear.y = src->ParseFloat();
		return true;
	}
	if ( idStr::Icmp( _name, "wantenter" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_WANTENTER;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "naturalmatscale" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_NATURALMAT;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "noclip" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_NOCLIP;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "nocursor" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_NOCURSOR;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "menugui" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_MENUGUI;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "modal" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_MODAL;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "invertrect" ) == 0 ) {
		if ( src->ParseBool() ) {
			flags |= WIN_INVERTRECT;
		}
		return true;
	}
	if ( idStr::Icmp( _name, "name" ) == 0 ) {
		ParseString( src, name );
		return true;
	}
	if ( idStr::Icmp( _name, "play" ) == 0 ) {
		common->Warning( "play encountered during gui parse.. see Robert\n" );
		idStr playStr;
		ParseString( src, playStr );
		return true;
	}
	if ( idStr::Icmp( _name, "comment" ) == 0 ) {
		ParseString( src, comment );
		return true;
	}
	if ( idStr::Icmp( _name, "font" ) == 0 ) {
		idStr fontStr;
		ParseString( src, fontStr );
		fontNum = dc->FindFont( fontStr );
		return true;
	}
	return false;
}

/*
================
idWindow::ParseRegEntry
================
*/
bool idWindow::ParseRegEntry( const char *name, idParser *src ) {
	idStr work = name;
	work.ToLower();

	idWinVar *var = GetWinVarByName( work );
	if ( var ) {
		for ( const idRegEntry &entry : registerVars ) {
			if ( work.Icmp( entry.name ) == 0 ) {
				regList.AddReg( work, entry.type, src, this, var );
				return true;
			}
		}
	}

	// not predefined so just read the next token and add it to the state
	idToken token;
	if ( !src->ReadToken( &token ) ) {
		return true;
	}

	if ( !var ) {
		if ( token.type == TT_NUMBER && ( token.subtype & TT_INTEGER ) ) {
			var = new idWinInt();
		} else if ( token.type == TT_NUMBER && ( token.subtype & TT_FLOAT ) ) {
			var = new idWinFloat();
		} else {
			var = new idWinStr();
		}
		var->SetName( work );
		definedVars.Append( var );
	}

	var->Set( token );
	return true;
}

/*
================
idWindow::SetInitialState
================
*/
void idWindow::SetInitialState( const char *_name ) {
	name = _name;
	matScalex = 1.0;
	matScaley = 1.0;
	forceAspectWidth = 640.0;
	forceAspectHeight = 480.0;
	noTime = false;
	visible = true;
	flags = 0;
}

/*
================
idWindow::NewChild

Returns null if there is no such type of window.
================
*/
idWindow *idWindow::NewChild( const char *type ) {
	if ( idStr::Cmp( type, "editDef" ) == 0 ) {
		return new idEditWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "choiceDef" ) == 0 ) {
		return new idChoiceWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "sliderDef" ) == 0 ) {
		return new idSliderWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "markerDef" ) == 0 ) {
		return new idMarkerWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "bindDef" ) == 0 ) {
		return new idBindWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "listDef" ) == 0 ) {
		return new idListWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "fieldDef" ) == 0 ) {
		return new idFieldWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "renderDef" ) == 0 ) {
		return new idRenderWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "gameSSDDef" ) == 0 ) {
		return new idGameSSDWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "gameBearShootDef" ) == 0 ) {
		return new idGameBearShootWindow( dc, gui );
	}
	if ( idStr::Cmp( type, "gameBustOutDef" ) == 0 ) {
		return new idGameBustOutWindow( dc, gui );
	}
	return nullptr;
}

/*
================
idWindow::ParseWindow

A plain window. One that does nothing but draw becomes a simple one.
================
*/
void idWindow::ParseWindow( idParser *src, bool rebuild ) {
	idToken token;

	src->ExpectTokenType( TT_NAME, 0, &token );
	src->UnreadToken( &token );

	// a second definition replaces the first
	const drawWin_t old = FindChildByName( token );
	if ( old.win ) {
		idWindow *const oldParent = old.win->parent;
		const int       oldID = old.win->childID;

		old.win->Parse( src, rebuild );
		old.win->parent = oldParent;
		old.win->childID = oldID;
		return;
	}

	auto win = std::make_unique<idWindow>( dc, gui );
	win->Parse( src, rebuild );
	win->SetParent( this );

	if ( win->IsSimple() ) {
		drawWindows.Append( { nullptr, new idSimpleWindow( win.get() ) } );
	} else {
		idWindow *child = win.release();
		InsertChild( child );
		SetFocus( child, false );
	}
}

/*
================
idWindow::DefineVar

Take in a new variable, its name and expressions are next in the source.
================
*/
void idWindow::DefineVar(
	idParser *src, idWinVar *var, idRegister::REGTYPE type ) {
	idToken token;

	src->ReadToken( &token );
	token.ToLower();

	var->SetName( token );
	definedVars.Append( var );
	regList.AddReg( token, type, src, this, var );
}

/*
================
idWindow::Parse
================
*/
bool idWindow::Parse( idParser *src, bool rebuild ) {
	idToken token;

	if ( rebuild ) {
		CleanUp();
	}

	timeLineEvents.DeleteContents( true );
	namedEvents.DeleteContents( true );
	transitions.Clear();

	src->ExpectTokenType( TT_NAME, 0, &token );

	SetInitialState( token );

	src->ExpectTokenString( "{" );
	src->ExpectAnyToken( &token );

	bool ret = true;

	while ( token != "}" ) {
		if ( token == "windowDef" ) {
			ParseWindow( src, rebuild );
		} else if ( token == "animationDef" ) {
			visible = false;
			rect = idRectangle( 0, 0, 0, 0 );
			ParseWindow( src, rebuild );
		} else if ( idWindow *child = NewChild( token ) ) {
			child->Parse( src, rebuild );
			InsertChild( child );
		} else if ( token == "onNamedEvent" ) {
			if ( !src->ReadToken( &token ) ) {
				src->Error( "Expected event name" );
				ret = false;
				break;
			}

			auto *ev = new rvNamedEvent( token );
			namedEvents.Append( ev );

			if ( !ParseScript( src, ev->mEvent ) ) {
				ret = false;
				break;
			}
		} else if ( token == "onTime" ) {
			if ( !src->ReadToken( &token ) ) {
				src->Error( "Unexpected end of file" );
				ret = false;
				break;
			}

			auto *ev = new idTimeLineEvent;
			ev->time = atoi( token );
			ev->pending = true;
			timeLineEvents.Append( ev );

			if ( !ParseScript( src, ev->event ) ) {
				ret = false;
				break;
			}
		} else if ( token == "definefloat" || token == "float" ) {
			DefineVar( src, new idWinFloat(), idRegister::FLOAT );
		} else if ( token == "definevec4" ) {
			// Only the desktop is sure to stay: a simple window is replaced
			// once it has been parsed.
			gui->GetDesktop()->DefineVar(
				src, new idWinVec4(), idRegister::VEC4 );
		} else if ( !ParseScriptEntry( token, src )
			&& !ParseInternalVar( token, src ) ) {
			ParseRegEntry( token, src );
		}

		if ( !src->ReadToken( &token ) ) {
			src->Error( "Unexpected end of file" );
			ret = false;
			break;
		}
	}

	if ( ret ) {
		EvalRegs( -1, true );
	}

	SetupFromState();
	PostParse();

	return ret;
}

/*
================
idWindow::FindChildByName

This window or one below it
================
*/
drawWin_t idWindow::FindChildByName( const char *_name ) {
	if ( idStr::Icmp( name, _name ) == 0 ) {
		return { this, nullptr };
	}

	for ( int i = 0; i < drawWindows.Num(); i++ ) {
		if ( drawWindows[i].win ) {
			const drawWin_t win = drawWindows[i].win->FindChildByName( _name );
			if ( win ) {
				return win;
			}
		} else if ( idStr::Icmp( drawWindows[i].simp->name, _name ) == 0 ) {
			return drawWindows[i];
		}
	}
	return {};
}

/*
================
drawWin_t::GetName
================
*/
const char *drawWin_t::GetName() const {
	if ( win ) {
		return win->GetName();
	}
	return simp ? simp->name.c_str() : "";
}

/*
================
drawWin_t::GetParent
================
*/
idWindow *drawWin_t::GetParent() const {
	if ( win ) {
		return win->GetParent();
	}
	return simp ? simp->GetParent() : nullptr;
}

/*
================
drawWin_t::GetWinVarByName
================
*/
idWinVar *drawWin_t::GetWinVarByName( const char *name ) const {
	if ( win ) {
		return win->GetWinVarByName( name );
	}
	return simp ? simp->GetWinVarByName( name ) : nullptr;
}

/*
================
drawWin_t::GetTransitionVar
================
*/
idWinVar *drawWin_t::GetTransitionVar( int index ) const {
	if ( win ) {
		return win->GetTransitionVar( index );
	}
	return simp ? simp->GetTransitionVar( index ) : nullptr;
}

/*
================
idWindow::AddTransition
================
*/
void idWindow::AddTransition( idWinVar *dest, idVec4 from, idVec4 to, int time,
	float accelTime, float decelTime ) {
	idTransitionData data;
	data.data = dest;
	data.interp.Init(
		gui->GetTime(), accelTime * time, decelTime * time, time, from, to );
	transitions.Append( data );
}

/*
================
idWindow::CanTransition

Whether transitions know the type of a variable
================
*/
bool idWindow::CanTransition( const idWinVar *var ) {
	return dynamic_cast<const idWinVec4 *>( var )
		|| dynamic_cast<const idWinRectangle *>( var )
		|| dynamic_cast<const idWinFloat *>( var );
}

/*
================
idWindow::StartTransition
================
*/
void idWindow::StartTransition() {
	flags |= WIN_INTRANSITION;
}

/*
================
idWindow::ResetCinematics
================
*/
void idWindow::ResetCinematics() {
	if ( background ) {
		background->ResetCinematicTime( gui->GetTime() );
	}
}

/*
================
idWindow::ResetTime
================
*/
void idWindow::ResetTime( int t ) {
	timeLine = gui->GetTime() - t;

	int i, c = timeLineEvents.Num();
	for ( i = 0; i < c; i++ ) {
		if ( timeLineEvents[i]->time >= t ) {
			timeLineEvents[i]->pending = true;
		}
	}

	noTime = false;

	c = transitions.Num();
	for ( i = 0; i < c; i++ ) {
		if ( transitions[i].interp.IsDone( gui->GetTime() ) ) {
			transitions.RemoveIndex( i );
			i--;
			c--;
		}
	}
}

/*
================
idWindow::RunScriptList
================
*/
bool idWindow::RunScriptList( idGuiScriptList *src ) {
	if ( src == nullptr ) {
		return false;
	}
	src->Execute( this );
	return true;
}

/*
================
idWindow::RunScript
================
*/
bool idWindow::RunScript( int n ) {
	if ( n >= ON_MOUSEENTER && n < SCRIPT_COUNT ) {
		return RunScriptList( scripts[n].get() );
	}
	return false;
}

/*
================
idWindow::AddRegister

Returns -1 if there are too many.
================
*/
int idWindow::AddRegister( float value, bool temporary ) {
	// these get their values with each evaluation
	while ( expressionRegisters.Num() < WEXP_REG_NUM_PREDEFINED ) {
		expressionRegisters.Append( 0.0f );
		registerIsTemporary.Append( true );
	}

	if ( expressionRegisters.Num() >= MAX_EXPRESSION_REGISTERS ) {
		common->Warning(
			"gui %s hit MAX_EXPRESSION_REGISTERS", gui->GetSourceFile() );
		return -1;
	}

	registerIsTemporary.Append( temporary );
	return expressionRegisters.Append( value );
}

/*
================
idWindow::ExpressionConstant
================
*/
int idWindow::ExpressionConstant( float f ) {
	for ( int i = WEXP_REG_NUM_PREDEFINED; i < expressionRegisters.Num();
		i++ ) {
		if ( !registerIsTemporary[i] && expressionRegisters[i] == f ) {
			return i;
		}
	}

	return Max( 0, AddRegister( f, false ) );
}

/*
================
idWindow::EmitOp

Returns the register of the result.
================
*/
int idWindow::EmitOp( wexpOp_t op ) {
	if ( ops.Num() >= MAX_EXPRESSION_OPS ) {
		common->Warning(
			"gui %s hit MAX_EXPRESSION_OPS", gui->GetSourceFile() );
		return 0;
	}

	op.c = AddRegister( 0.0f, true );
	if ( op.c < 0 ) {
		return 0;
	}

	ops.Append( op );
	return op.c;
}

/*
================
idWindow::ParseTerm

Returns a register index
=================
*/
int idWindow::ParseTerm( idParser *src ) {
	idToken token;

	src->ReadToken( &token );

	if ( token == "(" ) {
		const int a = ParseExpression( src );
		src->ExpectTokenString( ")" );
		return a;
	}

	if ( !token.Icmp( "time" ) ) {
		return WEXP_REG_TIME;
	}

	// parse negative numbers
	if ( token == "-" ) {
		src->ReadToken( &token );
		if ( token.type == TT_NUMBER || token == "." ) {
			return ExpressionConstant( -token.GetFloatValue() );
		}
		src->Warning( "Bad negative number '%s'", token.c_str() );
		return 0;
	}

	if ( token.type == TT_NUMBER || token == "." ) {
		return ExpressionConstant( token.GetFloatValue() );
	}

	// see if it is a table name
	const idDecl *table =
		declManager->FindType( DECL_TABLE, token.c_str(), false );
	if ( table ) {
		wexpOp_t op{ .opType = WOP_TYPE_TABLE, .a = table->Index() };
		src->ExpectTokenString( "[" );
		op.b = ParseExpression( src );
		src->ExpectTokenString( "]" );
		return EmitOp( op );
	}

	return ParseVariable( src, token );
}

/*
================
idWindow::ParseVariable

Returns a register index
=================
*/
int idWindow::ParseVariable( idParser *src, const idToken &name ) {
	wexpOp_t op{ .opType = WOP_TYPE_VAR, .b = -1 };
	op.var = GetWinVarByName( name, true );

	const bool resolved = op.var != nullptr;

	if ( resolved ) {
		op.var->Init( name, this );

		if ( dynamic_cast<idWinStr *>( op.var ) ) {
			op.opType = WOP_TYPE_VARS;
			return EmitOp( op );
		}
		if ( dynamic_cast<idWinFloat *>( op.var )
			|| dynamic_cast<idWinInt *>( op.var )
			|| dynamic_cast<idWinBool *>( op.var ) ) {
			return EmitOp( op );
		}
		if ( !dynamic_cast<idWinVec4 *>( op.var ) ) {
			src->Warning(
				"Var expression not vec4, float or int '%s'", name.c_str() );
			return 0;
		}
	}

	idToken token;
	if ( src->ReadToken( &token ) ) {
		if ( token == "[" ) {
			op.b = ParseExpression( src );
			src->ExpectTokenString( "]" );
		} else {
			src->UnreadToken( &token );
		}
	}

	const int numOps = ops.Num();
	const int result = EmitOp( op );

	// the window may still come, FixupParms() looks again
	if ( !resolved && ops.Num() > numOps ) {
		unresolvedNames.Append( { numOps, name } );
	}
	return result;
}

// of the operators that go last: && || ?
static constexpr int TOP_PRIORITY = 4;

/*
=================
idWindow::ParseCondition

a ? b : d, of which the first two characters are gone. Returns a register
index.
=================
*/
int idWindow::ParseCondition( idParser *src, int a, int priority ) {
	wexpOp_t op{ .opType = WOP_TYPE_COND, .a = a };

	op.b = ParseExpressionPriority( src, priority );
	if ( src->ExpectTokenString( ":" ) ) {
		op.d = ParseExpressionPriority( src, priority - 1 );
	} else {
		op.d = ExpressionConstant( 0.0f );
	}

	// it has to come after all it depends on
	return EmitOp( op );
}

/*
=================
idWindow::ParseExpressionPriority

Returns a register index
=================
*/
int idWindow::ParseExpressionPriority( idParser *src, int priority ) {
	static const struct {
		const char  *token;
		int          priority;
		wexpOpType_t opType;
	} operators[] = {
		{ "*", 1, WOP_TYPE_MULTIPLY },
		{ "/", 1, WOP_TYPE_DIVIDE },
		{ "%", 1, WOP_TYPE_MOD }, // implied truncate both to integer
		{ "+", 2, WOP_TYPE_ADD },
		{ "-", 2, WOP_TYPE_SUBTRACT },
		{ ">", 3, WOP_TYPE_GT },
		{ ">=", 3, WOP_TYPE_GE },
		{ "<", 3, WOP_TYPE_LT },
		{ "<=", 3, WOP_TYPE_LE },
		{ "==", 3, WOP_TYPE_EQ },
		{ "!=", 3, WOP_TYPE_NE },
		{ "&&", 4, WOP_TYPE_AND },
		{ "||", 4, WOP_TYPE_OR },
	};

	if ( priority == 0 ) {
		return ParseTerm( src );
	}

	const int a = ParseExpressionPriority( src, priority - 1 );
	idToken   token;

	if ( !src->ReadToken( &token ) ) {
		// we won't get EOF in a real file, but we can
		// when parsing from generated strings
		return a;
	}

	for ( const auto &entry : operators ) {
		if ( entry.priority == priority && token == entry.token ) {
			// the rest goes first, so a - b - c is a - ( b - c )
			const int b = ParseExpressionPriority( src, priority );
			return EmitOp( { .opType = entry.opType, .a = a, .b = b } );
		}
	}
	if ( priority == TOP_PRIORITY && token == "?" ) {
		return ParseCondition( src, a, priority );
	}

	// assume that anything else terminates the expression
	// not too robust error checking...

	src->UnreadToken( &token );

	return a;
}

/*
================
idWindow::ParseExpression

Returns a register index
================
*/
int idWindow::ParseExpression( idParser *src ) {
	return ParseExpressionPriority( src, TOP_PRIORITY );
}

/*
===============
idWindow::EvaluateRegisters

Fills in the constants and the time, then all expressions are evaluated.
===============
*/
void idWindow::EvaluateRegisters( float *registers ) {
	for ( int i = WEXP_REG_NUM_PREDEFINED; i < expressionRegisters.Num();
		i++ ) {
		registers[i] = expressionRegisters[i];
	}
	registers[WEXP_REG_TIME] = gui->GetTime();

	for ( int i = 0; i < ops.Num(); i++ ) {
		const wexpOp_t &op = ops[i];
		float          &result = registers[op.c];

		// the operands of variables and tables are not registers
		if ( op.opType == WOP_TYPE_VAR ) {
			result = op.var ? op.var->x() : 0.0f;

			// only vectors have components
			if ( op.var && op.b >= 0 && registers[op.b] >= 0
				&& registers[op.b] < 4 ) {
				const idVec4 &vec = *static_cast<const idWinVec4 *>( op.var );
				result = vec[(int)registers[op.b]];
			}
			continue;
		}
		if ( op.opType == WOP_TYPE_VARS ) {
			result = atof( op.var->c_str() );
			continue;
		}
		if ( op.opType == WOP_TYPE_TABLE ) {
			const idDeclTable *table = static_cast<const idDeclTable *>(
				declManager->DeclByIndex( DECL_TABLE, op.a ) );
			result = table->TableLookup( registers[op.b] );
			continue;
		}

		const float a = registers[op.a];
		const float b = registers[op.b];

		switch ( op.opType ) {
			case WOP_TYPE_ADD: result = a + b; break;
			case WOP_TYPE_SUBTRACT: result = a - b; break;
			case WOP_TYPE_MULTIPLY: result = a * b; break;
			case WOP_TYPE_DIVIDE:
				if ( b == 0.0f ) {
					common->Warning( "Divide by zero in window '%s' in %s",
						GetName(), gui->GetSourceFile() );
					result = a;
				} else {
					result = a / b;
				}
				break;
			case WOP_TYPE_MOD: {
				const int divisor = (int)b;
				result = (int)a % ( divisor != 0 ? divisor : 1 );
				break;
			}
			case WOP_TYPE_GT: result = a > b; break;
			case WOP_TYPE_GE: result = a >= b; break;
			case WOP_TYPE_LT: result = a < b; break;
			case WOP_TYPE_LE: result = a <= b; break;
			case WOP_TYPE_EQ: result = a == b; break;
			case WOP_TYPE_NE: result = a != b; break;
			case WOP_TYPE_AND: result = a && b; break;
			case WOP_TYPE_OR: result = a || b; break;
			case WOP_TYPE_COND: result = a ? b : registers[op.d]; break;
			default: common->FatalError( "R_EvaluateExpression: bad opcode" );
		}
	}
}

/*
================
idWindow::ReadFromDemoFile
================
*/
void idWindow::ReadFromDemoFile( class idDemoFile *f, bool rebuild ) {
	// should never hit unless we re-enable WRITE_GUIS
	assert( false );
}

/*
================
idWindow::WriteToDemoFile
================
*/
void idWindow::WriteToDemoFile( class idDemoFile *f ) {
	// should never hit unless we re-enable WRITE_GUIS
	assert( false );
}

/*
===============
idWindow::WriteSaveGameTransition
===============
*/
void idWindow::WriteSaveGameTransition(
	const idTransitionData &trans, idFile *savefile ) {
	idWindow *desktop = gui->GetDesktop();
	drawWin_t owner;
	int       index = desktop->FindTransitionVar( trans.data, owner );

	// a name may be there more than once, and only the first can be found
	if ( desktop->FindChildByName( owner.GetName() ).GetTransitionVar( index )
		!= trans.data ) {
		index = TRANSITION_NONE;
	}

	savefile->WriteInt( index );
	if ( index != TRANSITION_NONE ) {
		savefile->WriteString( owner.GetName() );
		savefile->Write( &trans.interp, sizeof( trans.interp ) );
	}
}

/*
===============
idWindow::ReadSaveGameTransition
===============
*/
void idWindow::ReadSaveGameTransition( idFile *savefile ) {
	int              index;
	idStr            winName;
	idTransitionData trans;

	savefile->ReadInt( index );
	if ( index == TRANSITION_NONE ) {
		return;
	}
	savefile->ReadString( winName );
	savefile->Read( &trans.interp, sizeof( trans.interp ) );

	trans.data =
		gui->GetDesktop()->FindChildByName( winName ).GetTransitionVar( index );
	if ( CanTransition( trans.data ) ) {
		transitions.Append( trans );
	}
}

/*
===============
idWindow::WriteToSaveGame
===============
*/
void idWindow::WriteToSaveGame( idFile *savefile ) {
	int i;

	savefile->WriteString( cmd );

	savefile->Write( &actualX, sizeof( actualX ) );
	savefile->Write( &actualY, sizeof( actualY ) );
	savefile->Write( &childID, sizeof( childID ) );
	savefile->Write( &flags, sizeof( flags ) );
	savefile->Write( &lastTimeRun, sizeof( lastTimeRun ) );
	savefile->Write( &drawRect, sizeof( drawRect ) );
	savefile->Write( &clientRect, sizeof( clientRect ) );
	savefile->Write( &origin, sizeof( origin ) );
	savefile->Write( &fontNum, sizeof( fontNum ) );
	savefile->Write( &timeLine, sizeof( timeLine ) );
	savefile->Write( &xOffset, sizeof( xOffset ) );
	savefile->Write( &yOffset, sizeof( yOffset ) );
	savefile->Write( &cursor, sizeof( cursor ) );
	savefile->Write( &forceAspectWidth, sizeof( forceAspectWidth ) );
	savefile->Write( &forceAspectHeight, sizeof( forceAspectHeight ) );
	savefile->Write( &matScalex, sizeof( matScalex ) );
	savefile->Write( &matScaley, sizeof( matScaley ) );
	savefile->Write( &borderSize, sizeof( borderSize ) );
	savefile->Write( &textAlign, sizeof( textAlign ) );
	savefile->Write( &textAlignx, sizeof( textAlignx ) );
	savefile->Write( &textAligny, sizeof( textAligny ) );
	savefile->Write( &textShadow, sizeof( textShadow ) );
	savefile->Write( &shear, sizeof( shear ) );

	savefile->WriteString( name );
	savefile->WriteString( comment );

	// WinVars
	noTime.WriteToSaveGame( savefile );
	visible.WriteToSaveGame( savefile );
	rect.WriteToSaveGame( savefile );
	backColor.WriteToSaveGame( savefile );
	matColor.WriteToSaveGame( savefile );
	foreColor.WriteToSaveGame( savefile );
	hoverColor.WriteToSaveGame( savefile );
	borderColor.WriteToSaveGame( savefile );
	textScale.WriteToSaveGame( savefile );
	noEvents.WriteToSaveGame( savefile );
	rotate.WriteToSaveGame( savefile );
	text.WriteToSaveGame( savefile );
	backGroundName.WriteToSaveGame( savefile );
	hideCursor.WriteToSaveGame( savefile );

	// Defined Vars
	for ( i = 0; i < definedVars.Num(); i++ ) {
		definedVars[i]->WriteToSaveGame( savefile );
	}

	savefile->Write( &textRect, sizeof( textRect ) );

	// Window pointers saved as the child ID of the window
	int winID;

	winID = focusedChild ? focusedChild->childID : -1;
	savefile->Write( &winID, sizeof( winID ) );

	winID = captureChild ? captureChild->childID : -1;
	savefile->Write( &winID, sizeof( winID ) );

	winID = overChild ? overChild->childID : -1;
	savefile->Write( &winID, sizeof( winID ) );

	// Scripts
	for ( i = 0; i < SCRIPT_COUNT; i++ ) {
		if ( scripts[i] ) {
			scripts[i]->WriteToSaveGame( savefile );
		}
	}

	// TimeLine Events
	for ( i = 0; i < timeLineEvents.Num(); i++ ) {
		savefile->WriteBool( timeLineEvents[i]->pending );
		savefile->WriteInt( timeLineEvents[i]->time );
		timeLineEvents[i]->event.WriteToSaveGame( savefile );
	}

	// Transitions
	int num = transitions.Num();

	savefile->Write( &num, sizeof( num ) );
	for ( i = 0; i < transitions.Num(); i++ ) {
		WriteSaveGameTransition( transitions[i], savefile );
	}

	// Named Events
	for ( i = 0; i < namedEvents.Num(); i++ ) {
		savefile->WriteString( namedEvents[i]->mName );
		namedEvents[i]->mEvent.WriteToSaveGame( savefile );
	}

	// regList
	regList.WriteToSaveGame( savefile );

	// Save children
	for ( i = 0; i < drawWindows.Num(); i++ ) {
		drawWin_t window = drawWindows[i];

		if ( window.simp ) {
			window.simp->WriteToSaveGame( savefile );
		} else if ( window.win ) {
			window.win->WriteToSaveGame( savefile );
		}
	}
}

/*
===============
idWindow::ReadFromSaveGame
===============
*/
void idWindow::ReadFromSaveGame( idFile *savefile ) {
	int i;

	transitions.Clear();

	savefile->ReadString( cmd );

	savefile->Read( &actualX, sizeof( actualX ) );
	savefile->Read( &actualY, sizeof( actualY ) );
	savefile->Read( &childID, sizeof( childID ) );
	savefile->Read( &flags, sizeof( flags ) );
	savefile->Read( &lastTimeRun, sizeof( lastTimeRun ) );
	savefile->Read( &drawRect, sizeof( drawRect ) );
	savefile->Read( &clientRect, sizeof( clientRect ) );
	savefile->Read( &origin, sizeof( origin ) );
	savefile->Read( &fontNum, sizeof( fontNum ) );
	savefile->Read( &timeLine, sizeof( timeLine ) );
	savefile->Read( &xOffset, sizeof( xOffset ) );
	savefile->Read( &yOffset, sizeof( yOffset ) );
	savefile->Read( &cursor, sizeof( cursor ) );
	savefile->Read( &forceAspectWidth, sizeof( forceAspectWidth ) );
	savefile->Read( &forceAspectHeight, sizeof( forceAspectHeight ) );
	savefile->Read( &matScalex, sizeof( matScalex ) );
	savefile->Read( &matScaley, sizeof( matScaley ) );
	savefile->Read( &borderSize, sizeof( borderSize ) );
	savefile->Read( &textAlign, sizeof( textAlign ) );
	savefile->Read( &textAlignx, sizeof( textAlignx ) );
	savefile->Read( &textAligny, sizeof( textAligny ) );
	savefile->Read( &textShadow, sizeof( textShadow ) );
	savefile->Read( &shear, sizeof( shear ) );

	savefile->ReadString( name );
	savefile->ReadString( comment );

	// WinVars
	noTime.ReadFromSaveGame( savefile );
	visible.ReadFromSaveGame( savefile );
	rect.ReadFromSaveGame( savefile );
	backColor.ReadFromSaveGame( savefile );
	matColor.ReadFromSaveGame( savefile );
	foreColor.ReadFromSaveGame( savefile );
	hoverColor.ReadFromSaveGame( savefile );
	borderColor.ReadFromSaveGame( savefile );
	textScale.ReadFromSaveGame( savefile );
	noEvents.ReadFromSaveGame( savefile );
	rotate.ReadFromSaveGame( savefile );
	text.ReadFromSaveGame( savefile );
	backGroundName.ReadFromSaveGame( savefile );

	if ( session->GetSaveGameVersion() >= 17 ) {
		hideCursor.ReadFromSaveGame( savefile );
	} else {
		hideCursor = false;
	}

	// Defined Vars
	for ( i = 0; i < definedVars.Num(); i++ ) {
		definedVars[i]->ReadFromSaveGame( savefile );
	}

	savefile->Read( &textRect, sizeof( textRect ) );

	// Window pointers saved as the child ID of the window
	int winID = -1;

	savefile->Read( &winID, sizeof( winID ) );
	for ( i = 0; i < children.Num(); i++ ) {
		if ( children[i]->childID == winID ) {
			focusedChild = children[i];
		}
	}
	savefile->Read( &winID, sizeof( winID ) );
	for ( i = 0; i < children.Num(); i++ ) {
		if ( children[i]->childID == winID ) {
			captureChild = children[i];
		}
	}
	savefile->Read( &winID, sizeof( winID ) );
	for ( i = 0; i < children.Num(); i++ ) {
		if ( children[i]->childID == winID ) {
			overChild = children[i];
		}
	}

	// Scripts
	for ( i = 0; i < SCRIPT_COUNT; i++ ) {
		if ( scripts[i] ) {
			scripts[i]->ReadFromSaveGame( savefile );
		}
	}

	// TimeLine Events
	for ( i = 0; i < timeLineEvents.Num(); i++ ) {
		savefile->ReadBool( timeLineEvents[i]->pending );
		savefile->ReadInt( timeLineEvents[i]->time );
		timeLineEvents[i]->event.ReadFromSaveGame( savefile );
	}

	// Transitions
	int num;
	savefile->Read( &num, sizeof( num ) );
	for ( i = 0; i < num; i++ ) {
		ReadSaveGameTransition( savefile );
	}

	// Named Events
	for ( i = 0; i < namedEvents.Num(); i++ ) {
		savefile->ReadString( namedEvents[i]->mName );
		namedEvents[i]->mEvent.ReadFromSaveGame( savefile );
	}

	// regList
	regList.ReadFromSaveGame( savefile );

	// Read children
	for ( i = 0; i < drawWindows.Num(); i++ ) {
		drawWin_t window = drawWindows[i];

		if ( window.simp ) {
			window.simp->ReadFromSaveGame( savefile );
		} else if ( window.win ) {
			window.win->ReadFromSaveGame( savefile );
		}
	}
}

/*
===============
idWindow::NumTransitions
===============
*/
int idWindow::NumTransitions() {
	int c = transitions.Num();
	for ( int i = 0; i < children.Num(); i++ ) {
		c += children[i]->NumTransitions();
	}
	return c;
}

/*
===============
idWindow::AddChild
===============
*/
void idWindow::AddChild( idWindow *win ) {
	win->childID = children.Append( win );
}

/*
================
idWindow::FixupParms
================
*/
void idWindow::FixupParms() {
	for ( int i = 0; i < children.Num(); i++ ) {
		children[i]->FixupParms();
	}
	for ( const auto &script : scripts ) {
		if ( script ) {
			script->FixupParms( this );
		}
	}
	for ( int i = 0; i < timeLineEvents.Num(); i++ ) {
		timeLineEvents[i]->event.FixupParms( this );
	}
	for ( int i = 0; i < namedEvents.Num(); i++ ) {
		namedEvents[i]->mEvent.FixupParms( this );
	}

	// all windows are there now
	for ( int i = 0; i < unresolvedNames.Num(); i++ ) {
		wexpOp_t &op = ops[unresolvedNames[i].op];

		op.var = GetWinVarByName( unresolvedNames[i].name, true );
		if ( !dynamic_cast<idWinVec4 *>( op.var ) ) {
			op.b = -1;
		}
	}
	unresolvedNames.Clear();

	if ( flags & WIN_DESKTOP ) {
		CalcRects( 0, 0 );
	}
}

/*
================
idWindow::IsSimple
================
*/
bool idWindow::IsSimple() {
	// dont do simple windows when in gui editor
	if ( com_editors & EDITOR_GUI ) {
		return false;
	}

	if ( ops.Num() ) {
		return false;
	}
	if ( flags & ( WIN_HCENTER | WIN_VCENTER ) ) {
		return false;
	}
	if ( children.Num() || drawWindows.Num() ) {
		return false;
	}
	for ( int i = 0; i < SCRIPT_COUNT; i++ ) {
		if ( scripts[i] ) {
			return false;
		}
	}
	if ( timeLineEvents.Num() ) {
		return false;
	}

	if ( namedEvents.Num() ) {
		return false;
	}

	return true;
}

/*
================
idWindow::Interactive
================
*/
bool idWindow::Interactive() {
	if ( scripts[ON_ACTION] ) {
		return true;
	}
	int c = children.Num();
	for ( int i = 0; i < c; i++ ) {
		if ( children[i]->Interactive() ) {
			return true;
		}
	}
	return false;
}

/*
================
idWindow::SetChildWinVarVal
================
*/
void idWindow::SetChildWinVarVal(
	const char *name, const char *var, const char *val ) {
	idWinVar *wv = FindChildByName( name ).GetWinVarByName( var );

	if ( wv ) {
		wv->Set( val );
		wv->SetEval( false );
	}
}

/*
================
idWindow::GetChildCount

Returns the number of children
================
*/
int idWindow::GetChildCount() {
	return drawWindows.Num();
}

/*
================
idWindow::GetChild

Returns the child window at the given index
================
*/
idWindow *idWindow::GetChild( int index ) {
	return drawWindows[index].win;
}

/*
================
idWindow::GetChildIndex

Returns the index of the given child window
================
*/
int idWindow::GetChildIndex( idWindow *window ) {
	int find;
	for ( find = 0; find < drawWindows.Num(); find++ ) {
		if ( drawWindows[find].win == window ) {
			return find;
		}
	}
	return -1;
}

/*
================
idWindow::InsertChild

Take in a window that no gui file defines, on top of the others.
================
*/
void idWindow::InsertChild( idWindow *win ) {
	AddChild( win );
	win->SetParent( this );
	drawWindows.Append( { win, nullptr } );
}

/*
================
idWindow::AddScroller
================
*/
idSliderWindow *idWindow::AddScroller( bool horizontal, float &sizeBias ) {
	const char *thumbImage = "guis/assets/scrollbar_thumb.tga";
	const char *barImage = "guis/assets/scrollbarv.tga";
	const char *scrollerName = "_scrollerWinV";

	if ( horizontal ) {
		barImage = "guis/assets/scrollbarh.tga";
		scrollerName = "_scrollerWinH";
	}

	const idMaterial *mat = declManager->FindMaterial( barImage );
	mat->SetSort( SS_GUI );

	idRectangle scrollRect( 0, 0, clientRect.w, clientRect.h );
	if ( horizontal ) {
		sizeBias = mat->GetImageHeight();
		scrollRect.y = clientRect.h - sizeBias;
		scrollRect.h = sizeBias;
	} else {
		sizeBias = mat->GetImageWidth();
		scrollRect.x = clientRect.w - sizeBias;
		scrollRect.w = sizeBias;
	}

	auto *scroller = new idSliderWindow( dc, gui );

	scroller->InitWithDefaults( scrollerName, scrollRect, foreColor, matColor,
		mat->GetName(), thumbImage, !horizontal, true );
	InsertChild( scroller );
	scroller->SetBuddy( this );

	return scroller;
}

/*
================
idWindow::ScreenToClient
================
*/
void idWindow::ScreenToClient( idRectangle *r ) {
	int       x;
	int       y;
	idWindow *p;

	for ( p = this, x = 0, y = 0; p; p = p->parent ) {
		x += p->rect.x();
		y += p->rect.y();
	}

	r->x -= x;
	r->y -= y;
}

/*
================
idWindow::ClientToScreen
================
*/
void idWindow::ClientToScreen( idRectangle *r ) {
	int       x;
	int       y;
	idWindow *p;

	for ( p = this, x = 0, y = 0; p; p = p->parent ) {
		x += p->rect.x();
		y += p->rect.y();
	}

	r->x += x;
	r->y += y;
}
