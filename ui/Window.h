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

#pragma once

#include "Rectangle.h"
#include "DeviceContext.h"
#include "RegExp.h"
#include "Winvar.h"
#include "GuiScript.h"
#include "SimpleWindow.h"

const int WIN_CHILD = 0x00000001;
const int WIN_CAPTION = 0x00000002;
const int WIN_BORDER = 0x00000004;
const int WIN_SIZABLE = 0x00000008;
const int WIN_MOVABLE = 0x00000010;
const int WIN_FOCUS = 0x00000020;
const int WIN_CAPTURE = 0x00000040;
const int WIN_HCENTER = 0x00000080;
const int WIN_VCENTER = 0x00000100;
const int WIN_MODAL = 0x00000200;
const int WIN_INTRANSITION = 0x00000400;
const int WIN_CANFOCUS = 0x00000800;
const int WIN_SELECTED = 0x00001000;
const int WIN_TRANSFORM = 0x00002000;
const int WIN_HOLDCAPTURE = 0x00004000;
const int WIN_NOWRAP = 0x00008000;
const int WIN_NOCLIP = 0x00010000;
const int WIN_INVERTRECT = 0x00020000;
const int WIN_NATURALMAT = 0x00040000;
const int WIN_NOCURSOR = 0x00080000;
const int WIN_MENUGUI = 0x00100000;
const int WIN_ACTIVE = 0x00200000;
const int WIN_SHOWCOORDS = 0x00400000;
const int WIN_SHOWTIME = 0x00800000;
const int WIN_WANTENTER = 0x01000000;

const int WIN_DESKTOP = 0x10000000;

const int MAX_LIST_ITEMS = 1024;

enum wexpOpType_t {
	WOP_TYPE_ADD,
	WOP_TYPE_SUBTRACT,
	WOP_TYPE_MULTIPLY,
	WOP_TYPE_DIVIDE,
	WOP_TYPE_MOD,
	WOP_TYPE_TABLE,
	WOP_TYPE_GT,
	WOP_TYPE_GE,
	WOP_TYPE_LT,
	WOP_TYPE_LE,
	WOP_TYPE_EQ,
	WOP_TYPE_NE,
	WOP_TYPE_AND,
	WOP_TYPE_OR,
	WOP_TYPE_VAR,
	WOP_TYPE_VARS,
	WOP_TYPE_COND
};

enum wexpRegister_t {
	WEXP_REG_TIME,
	WEXP_REG_NUM_PREDEFINED
};

// Expressions are compiled to a list of operations on registers. The first
// registers are predefined, then come constants and results.
struct wexpOp_t {
	wexpOpType_t opType;
	int          a = 0; // registers, a is an index with WOP_TYPE_TABLE
	int          b = 0;
	int          c = 0; // the result
	int          d = 0;

	// WOP_TYPE_VAR: its number, or component b of a vector unless that is -1
	// WOP_TYPE_VARS: the number in its text
	idWinVar *var = nullptr;
};

// A variable that an expression names before it is there
struct wexpName_t {
	int   op;
	idStr name;
};

// A variable that every window has, and its type.
struct idRegEntry {
	const char         *name;
	idRegister::REGTYPE type;
};

class idWindow;

// A script that runs a number of milliseconds after the time line started.
struct idTimeLineEvent {
	int             time = 0;
	idGuiScriptList event;
	bool            pending = false;

	size_t Size() { return sizeof( *this ) + event.Size(); }
};

// A script that the game or another script runs by its name.
class rvNamedEvent {
public:
	explicit rvNamedEvent( const char *name ) : mName( name ) {}
	size_t Size() { return sizeof( *this ) + mEvent.Size(); }

	idStr           mName;
	idGuiScriptList mEvent;
};

// A variable on its way from one value to another
struct idTransitionData {
	idWinVar                             *data;
	idInterpolateAccelDecelLinear<idVec4> interp;
};

class idSliderWindow;
class idUserInterfaceLocal;

// A rectangle of a gui with everything it can have: look, scripts, children.
// The other window types derive from it. Children are placed relative to it and
// drawn over it. One without scripts and children becomes an idSimpleWindow,
// which is smaller.
class idWindow {
public:
	idWindow( idDeviceContext *d, idUserInterfaceLocal *gui );
	virtual ~idWindow();

	enum {
		ON_MOUSEENTER = 0,
		ON_MOUSEEXIT,
		ON_ACTION,
		ON_ACTIVATE,
		ON_DEACTIVATE,
		ON_ESC,
		ON_FRAME,
		ON_TRIGGER,
		ON_ACTIONRELEASE,
		ON_ENTER,
		ON_ENTERRELEASE,
		SCRIPT_COUNT
	};

	static const char *ScriptNames[SCRIPT_COUNT];

	void SetDC( idDeviceContext *d );

	idDeviceContext *GetDC() { return dc; }

	idWindow *SetFocus( idWindow *w, bool scripts = true );

	idWindow *SetCapture( idWindow *w );
	void SetParent( idWindow *w );
	void SetFlag( unsigned int f );
	void ClearFlag( unsigned int f );
	unsigned GetFlags() { return flags; };
	void BringToTop( idWindow *w );
	void Size( float x, float y, float w, float h );
	void SetupFromState();
	void SetupBackground();
	drawWin_t FindChildByName( const char *name );
	idWindow *GetParent() { return parent; }
	idUserInterfaceLocal *GetGui() { return gui; };
	bool Contains( float x, float y );
	size_t Size();
	virtual size_t Allocated();

	virtual idWinVar *GetWinVarByName(
		const char *_name, bool winLookup = false, drawWin_t *owner = nullptr );

	idWinVar *GetTransitionVar( int index );
	int FindTransitionVar( const idWinVar *var, drawWin_t &owner );
	float GetMaxCharHeight();
	float GetMaxCharWidth();
	void SetFont();
	void SetInitialState( const char *_name );
	void AddChild( idWindow *win );
	void DebugDraw( int time, float x, float y );
	void CalcClientRect( float xofs, float yofs );
	void CommonInit();
	void CleanUp();
	void DrawBorderAndCaption( const idRectangle &drawRect );
	void SetupTransforms( float x, float y );
	bool Contains( const idRectangle &sr, float x, float y );
	const char *GetName() { return name; };

	virtual bool Parse( idParser *src, bool rebuild = true );
	virtual const char *HandleEvent(
		const sysEvent_t *event, bool *updateVisuals );
	void CalcRects( float x, float y );
	virtual void Redraw( float x, float y );

	virtual void PostParse();
	virtual void Activate( bool activate, idStr &act );
	virtual void Trigger();
	virtual void GainFocus();
	virtual void LoseFocus();
	virtual void GainCapture();
	virtual void LoseCapture();
	virtual void Draw( int time, float x, float y );
	virtual void MouseExit();
	virtual void MouseEnter();
	virtual void DrawBackground( const idRectangle &drawRect );
	virtual const char *RouteMouseCoords( float xd, float yd );
	virtual void SetBuddy( idWindow *buddy ) {};
	virtual void HandleBuddyUpdate( idWindow *buddy ) {};
	virtual void StateChanged( bool redraw );
	virtual void ReadFromDemoFile( class idDemoFile *f, bool rebuild = true );
	virtual void WriteToDemoFile( class idDemoFile *f );

	// SaveGame support
	void WriteSaveGameTransition(
		const idTransitionData &trans, idFile *savefile );
	virtual void WriteToSaveGame( idFile *savefile );
	void ReadSaveGameTransition( idFile *savefile );
	virtual void ReadFromSaveGame( idFile *savefile );

	void FixupParms();
	bool HasOps() { return ( ops.Num() > 0 ); };
	float EvalRegs( int test = -1, bool force = false );
	void StartTransition();
	static bool CanTransition( const idWinVar *var );
	void AddTransition( idWinVar *dest, idVec4 from, idVec4 to, int time,
		float accelTime, float decelTime );
	void ResetTime( int time );
	void ResetCinematics();

	int NumTransitions();

	bool ParseScript(
		idParser *src, idGuiScriptList &list, bool elseBlock = false );
	bool RunScript( int n );
	bool RunScriptList( idGuiScriptList *src );
	int ParseExpression( idParser *src );
	idRegisterList *RegList() { return &regList; }
	void AddCommand( const char *cmd );
	void AddUpdateVar( idWinVar *var );
	bool Interactive();
	void SetChildWinVarVal(
		const char *name, const char *var, const char *val );
	idWindow *GetFocusedChild();
	idWindow *GetCaptureChild();
	const char *GetComment() { return comment; }

	idStr cmd;

	virtual void RunNamedEvent( const char *eventName );

	void AddDefinedVar( idWinVar *var );

	int GetChildIndex( idWindow *window );
	int GetChildCount();
	idWindow *GetChild( int index );
	void InsertChild( idWindow *win );

	// add the scroll bar of a text or a list, sizeBias is the space it takes
	idSliderWindow *AddScroller( bool horizontal, float &sizeBias );

	void ScreenToClient( idRectangle *rect );
	void ClientToScreen( idRectangle *rect );

protected:
	friend class idSimpleWindow;
	friend class idUserInterfaceLocal;
	bool IsSimple();
	void UpdateWinVars();
	void DisableRegister( const char *_name );
	void Transition();
	void Time();
	bool RunTimeEvents( int time );

	int AddRegister( float value, bool temporary );
	int ExpressionConstant( float f );
	int EmitOp( wexpOp_t op );
	int ParseTerm( idParser *src );
	int ParseVariable( idParser *src, const idToken &name );
	int ParseCondition( idParser *src, int a, int priority );
	int ParseExpressionPriority( idParser *src, int priority );
	void EvaluateRegisters( float *registers );
	idWindow *NewChild( const char *type );
	void ParseWindow( idParser *src, bool rebuild );
	void DefineVar( idParser *src, idWinVar *var, idRegister::REGTYPE type );
	bool ParseScriptEntry( const char *name, idParser *src );
	bool ParseRegEntry( const char *name, idParser *src );
	virtual bool ParseInternalVar( const char *name, idParser *src );
	void ParseString( idParser *src, idStr &out );
	void ParseVec4( idParser *src, idVec4 &out );

	void RunChildCommand( idWindow *child );
	bool HitsChild( idWindow *child );
	bool ReleaseCapture();
	const char *SendToFocusedChild(
		const sysEvent_t *event, bool *updateVisuals );
	const char *HandleKey( const sysEvent_t *event, bool *updateVisuals );
	const char *HandleMouse1( const sysEvent_t *event, bool *updateVisuals );
	const char *HandleMouse2( const sysEvent_t *event, bool *updateVisuals );
	const char *HandleMouse3( const sysEvent_t *event );
	void MoveFocus( int direction );

	float        actualX; // physical coords
	float        actualY; // ''
	int          childID; // this childs id
	unsigned int flags;   // visible, focus, mouseover, cursor, border, etc..
	int          lastTimeRun; //
	idRectangle  drawRect;    // overall rect
	idRectangle  clientRect;  // client area
	idVec2       origin;

	int    timeLine; // time stamp used for various fx
	float  xOffset;
	float  yOffset;
	float  forceAspectWidth;
	float  forceAspectHeight;
	float  matScalex;
	float  matScaley;
	float  borderSize;
	float  textAlignx;
	float  textAligny;
	idStr  name;
	idStr  comment;
	idVec2 shear;

	signed char   textShadow;
	unsigned char fontNum;
	unsigned char cursor; //
	signed char   textAlign;

	idWinBool       noTime;  //
	idWinBool       visible; //
	idWinBool       noEvents;
	idWinRectangle  rect; // overall rect
	idWinVec4       backColor;
	idWinVec4       matColor;
	idWinVec4       foreColor;
	idWinVec4       hoverColor;
	idWinVec4       borderColor;
	idWinFloat      textScale;
	idWinFloat      rotate;
	idWinStr        text;
	idWinBackground backGroundName; //

	idList<idWinVar *> definedVars;
	idList<idWinVar *> updateVars;

	idRectangle       textRect;   // text extented rect
	const idMaterial *background; // background asset

	idWindow          *parent;   // parent window
	idList<idWindow *> children; // child windows
	idList<drawWin_t>  drawWindows;

	idWindow *focusedChild; // if a child window has the focus
	idWindow *captureChild; // if a child window has mouse capture
	idWindow *overChild;    // if a child window has mouse capture
	bool      hover;

	idDeviceContext *dc;

	idUserInterfaceLocal *gui;

	static idCVar gui_debug;
	static idCVar gui_edit;

	std::unique_ptr<idGuiScriptList> scripts[SCRIPT_COUNT];

	idList<idTimeLineEvent *> timeLineEvents;
	idList<idTransitionData>  transitions;
	idList<rvNamedEvent *>    namedEvents;

	idList<wexpOp_t>   ops; // evaluate to make expressionRegisters
	idList<wexpName_t> unresolvedNames;
	idList<float>      expressionRegisters;
	idList<bool>       registerIsTemporary;

	idRegisterList regList;

	idWinBool hideCursor;
};

ID_INLINE void idWindow::AddDefinedVar( idWinVar *var ) {
	definedVars.AddUnique( var );
}
