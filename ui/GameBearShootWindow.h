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

class idGameBearShootWindow;

// A picture that moves and turns, with a position on the window.
class BSEntity {
public:
	const idMaterial *material;
	idStr             materialName;
	float             width, height;
	bool              visible;

	idVec4 entColor;
	idVec2 position;
	float  rotation;
	float  rotationSpeed;
	idVec2 velocity;

	bool fadeIn;
	bool fadeOut;

	idGameBearShootWindow *game;

	BSEntity( idGameBearShootWindow *_game );
	virtual ~BSEntity();

	virtual void WriteToSaveGame( idFile *savefile );
	virtual void ReadFromSaveGame(
		idFile *savefile, idGameBearShootWindow *_game );

	void SetMaterial( const char *name );
	void SetSize( float _width, float _height );
	void SetVisible( bool isVisible );

	virtual void Update( float timeslice );
	virtual void Draw( idDeviceContext *dc );

private:
};

// A game in a gui: shoot a bear with a turret so that it lands on the goal, in
// changing wind. The gui starts it and gives the input through variables.
class idGameBearShootWindow : public idWindow {
public:
	idGameBearShootWindow( idDeviceContext *d, idUserInterfaceLocal *gui );
	~idGameBearShootWindow() override;

	void WriteToSaveGame( idFile *savefile ) override;
	void ReadFromSaveGame( idFile *savefile ) override;

	const char *HandleEvent(
		const sysEvent_t *event, bool *updateVisuals ) override;
	void PostParse() override;
	void Draw( int time, float x, float y ) override;
	idWinVar *GetWinVarByName( const char *_name, bool winLookup = false,
		drawWin_t *owner = nullptr ) override;

private:
	void CommonInit();
	BSEntity *ReadEntity( idFile *savefile );
	void ResetGameState();

	void UpdateBear();
	void UpdateHelicopter();
	void UpdateButtons();
	void UpdateGame();
	void UpdateScore();

	bool ParseInternalVar( const char *name, idParser *src ) override;

	idWinBool gamerunning;
	idWinBool onFire;
	idWinBool onContinue;
	idWinBool onNewGame;

	float timeSlice;
	float timeRemaining;
	bool  gameOver;

	int  currentLevel;
	int  goalsHit;
	bool updateScore;
	bool bearHitTarget;

	float bearScale;
	bool  bearIsShrinking;
	int   bearShrinkStartTime;

	float turretAngle;
	float turretForce;

	float windForce;
	int   windUpdateTime;

	idList<BSEntity *> entities;

	BSEntity *turret;
	BSEntity *bear;
	BSEntity *helicopter;
	BSEntity *goal;
	BSEntity *wind;
	BSEntity *gunblast;
};
