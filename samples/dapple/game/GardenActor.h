// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "Garden.h"
#include "GardenModel.h"

/*
==============================================================================

    What stands in the garden, as it is seen

    It hops, sways, blinks and opens its petals without any animation files.
    The rules know nothing of it, an actor only follows its piece.

==============================================================================
*/

// A value that follows another like a weight on a spring.
struct gardenSpring_t {
	float value = 0.0f;
	float speed = 0.0f;

	void Follow( float target, float stiffness, float damping, float seconds );
};

class idGardenActor {
public:
	idGardenActor( idRenderWorld *world, const char *model );

	// Appear after a while, or go. It grows and shrinks for that.
	void Enter( float delay );
	void Leave( float delay );
	bool IsGone() const { return isLeaving && size.value < 0.02f; }

	void PlaceAt( const idVec3 &cells );
	void SetFacing( float yaw ) { facing = yaw; }
	void Walk( const std::vector<gardenCell_t> &way, const idGarden &garden );
	bool IsWalking() const { return nextStop < stops.size(); }

	idVec3 Place() const { return place; }        // in cells
	float Size() const { return size.value; }     // 1 when it is there
	float Mood() const { return mood.value; }     // 1 is happy
	float Height() const { return lift.value; }   // above the ground
	float Growth() const { return growth.value; } // of a sprout

	// Follow a piece: is it happy, has it grown?
	void Follow( const gardenPiece_t &piece );
	void SetHeld( bool held ) { isHeld = held; }
	void SetHovered( bool hovered ) { isHovered = hovered; }

	void Cheer( float delay ); // jump for joy, after a while
	void Nudge();              // it was touched

	void Think( float seconds );

private:
	void Walk( float seconds );
	void Pose();
	void PoseHead( const char *joint, float amount );
	void PosePetals();
	void PoseSprout();
	void PoseFace( const char *joint );

	idGardenModel model;

	idVec3 place = vec3_origin;
	float  facing; // in degrees, the camera if nobody says else
	float  time = 0.0f;
	float  phase = 0.0f; // so that not all sway together
	float  wait = 0.0f;  // until it enters or leaves
	float  cheerIn = -1.0f;
	float  blinkIn = 1.0f;

	std::vector<idVec3> stops;
	size_t              nextStop = 0;
	float               walked = 0.0f;

	bool isLeaving = false;
	bool isHeld = false;
	bool isHovered = false;
	bool isHappy = true;
	bool isGrown = false;

	gardenSpring_t size;
	gardenSpring_t lift;
	gardenSpring_t squash; // above 0 is tall and thin
	gardenSpring_t mood;
	gardenSpring_t growth;
	gardenSpring_t lean; // of what is on top, when it is moved
};
