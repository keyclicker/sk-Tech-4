// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Garden.h"

/*
==============================================================================

    What lies flat on the screen

    Points are 480 to the height of the screen, whatever its shape, and round
    things stay round: the 640 to its width of the engine are its own.

==============================================================================
*/

enum class gardenButton_t {
	NONE,
	UNDO,
	RESTART,
	SOUND,
	LEVEL // one of them, see idGardenHud::LevelAt
};

enum class gardenAlign_t {
	LEFT,
	CENTER,
	RIGHT
};

// What the HUD shows, of the level and of the player.
struct gardenHud_t {
	idStr title;
	idStr hint;
	idStr praise; // empty as long as it isn't solved
	int   level = 0;
	int   numLevels = 0;
	int   numOpen = 0;
	bool  isTitle = false; // the name of the game is shown
	bool  isEnd = false;
	bool  canUndo = false;
	bool  isSilent = false;
	float sinceEnter = 0.0f; // seconds
	float sincePraise = 0.0f;
};

class idGardenHud {
public:
	void Init();
	void Resize( float aspect ) { width = HEIGHT * aspect; }

	// `pointer` goes from 0 to 1.
	gardenButton_t ButtonAt( const idVec2 &pointer, const gardenHud_t &shown );
	int LevelAt( const idVec2 &pointer, const gardenHud_t &shown ) const;
	void SetHovered( gardenButton_t button, int level );

	// Petals that fly up from here.
	void Scatter( const idVec2 &from, int count );
	void Think( float seconds );

	// What a piece lacks. `place` is where it stands, from 0 to 1.
	void DrawWish( gardenWish_t wish, const idVec2 &place, float size );
	// Try this: something moves from here to there.
	void DrawHand( const idVec2 &from, const idVec2 &to, float time );
	void DrawPetals();
	void Draw( const gardenHud_t &shown );

	static constexpr float HEIGHT = 480.0f;

private:
	struct petal_t {
		idVec2 place;
		idVec2 speed;
		float  angle;
		float  spin;
		float  age;
		int    color;
	};

	idVec2 ToPoints( const idVec2 &screen ) const {
		return idVec2( screen.x * width, screen.y * HEIGHT );
	}
	idVec2 ButtonPlace( gardenButton_t button ) const;
	idVec2 LevelPlace( int level, const gardenHud_t &shown ) const;

	void Picture( const idVec2 &middle, const idVec2 &size, float angle,
		const idMaterial *material, const idVec4 &color ) const;
	float TextWidth( const char *text, float size ) const;
	void Text( const idVec2 &place, float size, gardenAlign_t align,
		const idVec4 &color, const char *text,
		float maxWidth = idMath::INFINITY ) const;
	void DrawButton(
		gardenButton_t button, const idMaterial *icon, bool enabled ) const;
	void DrawLevels( const gardenHud_t &shown ) const;

	float                width = 640.0f;
	fontInfoEx_t         font = {};
	std::vector<petal_t> petals;
	idRandom             random;
	gardenButton_t       hovered = gardenButton_t::NONE;
	int                  hoveredLevel = -1;

	const idMaterial *sunIcon = nullptr;
	const idMaterial *shadeIcon = nullptr;
	const idMaterial *undoIcon = nullptr;
	const idMaterial *restartIcon = nullptr;
	const idMaterial *soundIcon = nullptr;
	const idMaterial *silentIcon = nullptr;
	const idMaterial *handIcon = nullptr;
	const idMaterial *bubble = nullptr;
	const idMaterial *dot = nullptr;
	const idMaterial *ring = nullptr;
	const idMaterial *petal = nullptr;
	const idMaterial *name = nullptr;
};
