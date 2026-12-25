// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../../idlib/Json.h"

#include "Garden.h"
#include "GardenCamera.h"
#include "GardenHud.h"
#include "GardenScene.h"
#include "GardenSound.h"
#include "SoloGame.h"

/*
==============================================================================

    Dapple

    A garden on an island. The player moves the sun over it, and a few of the
    things that make shade. The levels are maps/garden_0 and so on, the first
    is the title as well, and the last one the end.

    A level follows another without a map change of the engine: only what
    stands on the island goes and comes.

==============================================================================
*/

class idGardenGame final : public idSoloGame {
public:
	void Init() override;
	void Shutdown() override;

	void InitFromNewMap( const char *mapName, idRenderWorld *renderWorld,
		idSoundWorld *soundWorld, bool isServer, bool isClient,
		int randseed ) override;
	void MapShutdown() override;
	void CacheDictionaryMedia( const idDict *dict ) override;

	void HandleMainMenuCommands(
		const char *command, idUserInterface *gui ) override;
	gameReturn_t RunFrame( const usercmd_t *clientCmds ) override;
	bool Draw( int clientNum ) override;
	escReply_t HandleESC( idUserInterface **gui ) override;
	int GetTimeGroupTime( int ) override { return time; }
	bool HasCursor() const override { return true; }

	bool IsPlaying() const { return scene != nullptr; }
	void Undo();
	void Restart();
	void ToggleSound();

	// Hold the mouse there, for a program that plays. Nothing lets it go.
	struct pointer_t {
		idVec2 place;
		bool   isDown;
	};
	void SetPointer( const std::optional<pointer_t> &pointer );

	// For those who look at the game from outside, see GardenState.cpp.
	idJson State() const;
	std::optional<idJson> PieceState( const char *name ) const;

private:
	// what the player has in his hand, or could take
	enum class target_t {
		NOTHING,
		SUN,
		PIECE, // that moves
		PLANT, // that doesn't
		BUTTON
	};
	struct touch_t {
		target_t       target = target_t::NOTHING;
		int            index = -1; // of a piece or a level
		gardenButton_t button = gardenButton_t::NONE;
	};

	void EnterLevel( int number );
	void FrameCamera();
	void UpdateHud();

	pointer_t ReadPointer( const usercmd_t &command ) const;
	touch_t TouchAt( const idVec2 &pointer );
	void Press( const touch_t &touch, const idVec2 &pointer );
	void Drag( const idVec2 &pointer );
	void Release();
	void PressButton( const touch_t &touch );
	void ShowSteps( const std::vector<gardenPiece_t> &before );
	static int ToScene( const touch_t &touch );
	float SunTimeAt( const idVec2 &pointer ) const;

	void ThinkPlayer( const usercmd_t &command );
	void ThinkMoods();
	void ThinkEnd( float seconds );
	void Win();
	void DrawWishes();
	void DrawHelp();

	float Distance( const idVec2 &a, const idVec2 &b ) const;
	idVec2 PieceOnScreen( int piece ) const;
	idJson PieceToJson( const gardenPiece_t &piece ) const;
	void Report() const;

	std::unique_ptr<idGardenScene> scene;
	idGarden                       garden;
	idGardenCamera                 camera;
	idGardenHud                    hud;
	idGardenSound                  sound;
	gardenHud_t                    shown;

	int time = 0; // milliseconds
	int numTics = 0;
	int level = 0;

	std::optional<pointer_t> madeUpPointer;
	bool                     wasDown = false;
	touch_t                  hovered;
	touch_t                  held;
	idVec2                   grabbedAt = vec2_origin; // from its middle
	bool                     hasTouched = false;      // in this level

	int   numHappy = 0;
	float solvedFor = 0.0f; // seconds
	bool  isWon = false;
};
