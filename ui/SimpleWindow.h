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

class idUserInterfaceLocal;
class idDeviceContext;
class idSimpleWindow;

// One of the two kinds of window, or none
struct drawWin_t {
	idWindow       *win = nullptr;
	idSimpleWindow *simp = nullptr;

	explicit operator bool() const { return win || simp; }

	const char *GetName() const;
	idWindow *GetParent() const;
	idWinVar *GetWinVarByName( const char *name ) const;
	idWinVar *GetTransitionVar( int index ) const;
};

// The variables a transition can change, by their number in a saved game. The
// ones that a gui defines come after them.
enum transitionVar_t {
	TRANSITION_NONE = -1,
	TRANSITION_RECT,
	TRANSITION_BACKCOLOR,
	TRANSITION_MATCOLOR,
	TRANSITION_FORECOLOR,
	TRANSITION_HOVERCOLOR,
	TRANSITION_BORDERCOLOR,
	TRANSITION_TEXTSCALE,
	TRANSITION_ROTATE,
	TRANSITION_DEFINED
};

// A window that only draws: no children, scripts or expressions
class idSimpleWindow {
	friend class idWindow;

public:
	idSimpleWindow( idWindow *win );
	virtual ~idSimpleWindow();
	void Redraw( float x, float y );
	void StateChanged( bool redraw );

	idStr name;

	idWinVar *GetWinVarByName( const char *_name );
	idWinVar *GetTransitionVar( int index );
	size_t Size();

	idWindow *GetParent() { return mParent; }

	virtual void WriteToSaveGame( idFile *savefile );
	virtual void ReadFromSaveGame( idFile *savefile );

protected:
	void CalcClientRect( float xofs, float yofs );
	void SetupTransforms( float x, float y );
	void DrawBackground( const idRectangle &drawRect );
	void DrawBorderAndCaption( const idRectangle &drawRect );

	idUserInterfaceLocal *gui;
	idDeviceContext      *dc;
	int                   flags;
	idRectangle           drawRect;   // overall rect
	idRectangle           clientRect; // client area
	idRectangle           textRect;
	idVec2                origin;
	int                   fontNum;
	float                 matScalex;
	float                 matScaley;
	float                 borderSize;
	int                   textAlign;
	float                 textAlignx;
	float                 textAligny;
	int                   textShadow;

	idWinStr        text;
	idWinBool       visible;
	idWinRectangle  rect; // overall rect
	idWinVec4       backColor;
	idWinVec4       matColor;
	idWinVec4       foreColor;
	idWinVec4       borderColor;
	idWinFloat      textScale;
	idWinFloat      rotate;
	idWinVec2       shear;
	idWinBackground backGroundName;

	const idMaterial *background;

	idWindow *mParent;

	idWinBool hideCursor;
};
