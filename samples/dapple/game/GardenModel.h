// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

/*
==============================================================================

    A model in the world, whose joints the game moves by itself

==============================================================================
*/

// Where a joint is against the one it hangs on.
struct gardenJoint_t {
	idVec3 offset = vec3_origin; // added to the place it was made at
	idMat3 turn = mat3_identity;
	idVec3 scale = idVec3( 1.0f, 1.0f, 1.0f );
};

class idGardenModel {
public:
	idGardenModel( idRenderWorld *world, const char *name );
	~idGardenModel();

	idGardenModel( const idGardenModel & ) = delete;
	idGardenModel &operator=( const idGardenModel & ) = delete;

	// All joints as they were made. The first of them carries the others.
	void ResetPose();
	gardenJoint_t &Root() { return pose[0]; }
	bool HasJoint( const char *name ) const;
	gardenJoint_t &Joint( const char *name ); // one of its own if there is none

	// Take the pose and the place to the renderer, if they have changed.
	void Show( const idVec3 &origin, const idMat3 &axis );
	void Hide();

private:
	void PoseToMatrices();

	idRenderWorld *world;
	qhandle_t      handle = -1;
	renderEntity_t entity;

	std::vector<gardenJoint_t> pose;
	gardenJoint_t              missing;
	std::vector<idJointMat>    joints; // of the entity
	std::vector<idJointMat>    shown;
};
