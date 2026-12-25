// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <vector>

/*
==============================================================================

    The rules of the garden

    A board of cells with plants on it, things that throw a shadow, and a sun
    that goes over it on one path. A flower wants sun, a mushroom wants shade.
    It is solved when all of them have it at the same moment.

    Nothing here draws or makes a sound. Lengths are in cells, the origin is
    the middle of the board. The shapes that throw a shadow are those of the
    models, so what a player sees is what counts.

==============================================================================
*/

// how large a cell is in the world
constexpr float GARDEN_CELL = 32.0f;

struct gardenCell_t {
	int x = 0;
	int y = 0;

	bool operator==( const gardenCell_t & ) const = default;
};

enum class gardenWish_t {
	NONE,
	SUN,
	SHADE
};

// Something round that no light goes through.
struct gardenShape_t {
	idVec3 center;
	idVec3 radii;

	bool Blocks( const idVec3 &from, const idVec3 &to ) const;
};

// What an entityDef says about the pieces of one kind.
struct gardenKind_t {
	idStr        name;
	idStr        model;
	gardenWish_t wish = gardenWish_t::NONE;
	bool         isMovable = false;

	std::vector<gardenShape_t> shapes;
	std::vector<gardenShape_t> grown; // instead, for what grows in the sun

	// where it feels the sun: how high, and how far around
	float feelHeight = 0.0f;
	float feelReach = 0.0f;

	static gardenKind_t FromDef( const idDeclEntityDef &def );
};

struct gardenPiece_t {
	idStr               name;
	const gardenKind_t *kind = nullptr;
	gardenCell_t        cell;

	// of the last look at the sun
	bool isInSun = false;   // most of it is
	bool isInShade = false; // most of it is
	bool isGrown = false;

	bool IsHappy() const;
};

class idGarden {
public:
	// Take the board and the pieces from a map. False if it isn't one of ours.
	bool Load( const char *mapName );

	int Size() const { return size; }
	const idDict &Settings() const { return settings; }
	const std::vector<gardenPiece_t> &Pieces() const { return pieces; }

	// From 0, the morning, to 1, the evening.
	float Sun() const { return sun; }
	idVec3 SunPosition() const { return SunPosition( sun ); }
	idVec3 SunPosition( float time ) const;
	void SetSun( float time );

	// The cells on the way there, without the one it is on. Only a cell that
	// nothing stands on can be crossed. Nothing if there is no way.
	std::vector<gardenCell_t> FindWay( int piece, gardenCell_t to ) const;

	// The cell it can get to that is closest to a place on the board.
	gardenCell_t ClosestCell( int piece, const idVec2 &place ) const;
	void Move( int piece, gardenCell_t to );

	idVec3 Place( gardenCell_t cell ) const; // the middle of it
	gardenCell_t CellAt( const idVec2 &place ) const;
	bool IsOnBoard( gardenCell_t cell ) const;
	int PieceOn( gardenCell_t cell ) const; // -1 if there is none

	int NumWishes() const;
	int NumHappy() const;
	bool IsSolved() const { return NumHappy() == NumWishes(); }

	// A step is what a player did from pressing the mouse to letting it go.
	void KeepStep();
	bool CanUndo() const { return steps.size() > 1; }
	bool Undo();
	bool Restart();

private:
	struct step_t {
		float                     sun;
		std::vector<gardenCell_t> cells;

		bool operator==( const step_t & ) const = default;
	};

	const gardenKind_t *FindKind( const char *className );
	step_t CurrentStep() const;
	void Apply( const step_t &step );

	// Who is in the sun, and what has grown there.
	void Look();
	bool IsLit( const idVec3 &point, size_t owner, size_t numCasters,
		const std::vector<size_t> &order ) const;

	int    size = 0;
	float  sun = 0.0f;
	idDict settings; // those of the world

	std::vector<std::unique_ptr<gardenKind_t>> kinds;
	std::vector<gardenPiece_t>                 pieces;
	std::vector<step_t>                        steps; // the last one is now
};
