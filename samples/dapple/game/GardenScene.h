// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "GardenActor.h"
#include "GardenCamera.h"

/*
==============================================================================

    The garden in the world of the renderer

    The island and what stands on it, the sun with its path and its light, and
    the clouds. It looks at the rules and follows them, a little behind.

==============================================================================
*/

class idGardenScene {
public:
	explicit idGardenScene( idRenderWorld *world );
	~idGardenScene();

	idGardenScene( const idGardenScene & ) = delete;
	idGardenScene &operator=( const idGardenScene & ) = delete;

	// Take away what is there, and put a level in its place.
	void Enter( const idGarden &garden );

	// A piece and the sun, -1 if it isn't one of them.
	static constexpr int NOTHING = -1;
	static constexpr int THE_SUN = -2;

	void Think( const idGarden &garden, const idGardenCamera &camera,
		int hovered, int held, float seconds );
	void Draw( const idGardenCamera &camera, int time );

	idGardenActor &Actor( int piece ) { return *actors[piece]; }

	// On its way to the one of the rules.
	float Sun() const { return sun; }

private:
	static constexpr int NUM_DOTS = 25; // of the path of the sun

	void ThinkSun( const idGarden &garden, const idGardenCamera &camera,
		bool isTouched, float seconds );
	void ThinkClouds( const idGardenCamera &camera, float seconds );
	void DrawSky() const;

	using actor_t = std::unique_ptr<idGardenActor>;

	idRenderWorld       *world;
	std::vector<actor_t> actors; // as the pieces of the garden
	actor_t              island;
	int                  islandSize = 0;
	std::vector<actor_t> leaving;

	idGardenModel  sunModel;
	idGardenModel  path;
	idGardenModel  cloudModels[4];
	gardenSpring_t sunSize;
	gardenSpring_t pathSize;
	float          sun = 0.0f;
	float          time = 0.0f;
	qhandle_t      light = -1;

	const idMaterial *skies[3];
};
