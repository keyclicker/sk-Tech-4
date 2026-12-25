// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "Garden.h"
#include "GardenModel.h"

/*
================
idGardenModel::idGardenModel
================
*/
idGardenModel::idGardenModel( idRenderWorld *world, const char *name )
	: world( world ), entity() {
	entity.hModel = renderModelManager->FindModel( name );
	entity.axis = mat3_identity;
	for ( int i = SHADERPARM_RED; i <= SHADERPARM_ALPHA; i++ ) {
		entity.shaderParms[i] = 1.0f;
	}

	// a model that isn't there is a box without joints
	const int numJoints = entity.hModel->NumJoints();
	pose.resize( Max( numJoints, 1 ) );
	joints.resize( numJoints );
	entity.numJoints = numJoints;
	entity.joints = numJoints ? joints.data() : nullptr;

	// a jump and a grown leaf fit into it as well
	entity.bounds = entity.hModel->Bounds();
	entity.bounds.ExpandSelf( GARDEN_CELL * 1.5f );
}

idGardenModel::~idGardenModel() {
	Hide();
}

void idGardenModel::ResetPose() {
	std::ranges::fill( pose, gardenJoint_t() );
}

bool idGardenModel::HasJoint( const char *name ) const {
	return entity.hModel->GetJointHandle( name ) != INVALID_JOINT;
}

gardenJoint_t &idGardenModel::Joint( const char *name ) {
	const jointHandle_t joint = entity.hModel->GetJointHandle( name );

	if ( joint == INVALID_JOINT ) {
		missing = {};
		return missing;
	}
	return pose[joint];
}

/*
================
idGardenModel::PoseToMatrices
================
*/
void idGardenModel::PoseToMatrices() {
	const idMD5Joint  *skeleton = entity.hModel->GetJoints();
	const idJointQuat *made = entity.hModel->GetDefaultPose();

	std::vector<idMat3> turns( joints.size() );
	std::vector<idVec3> places( joints.size() );

	for ( size_t i = 0; i < joints.size(); i++ ) {
		const gardenJoint_t &joint = pose[i];
		const idMD5Joint    *parent = skeleton[i].parent;

		turns[i] = joint.turn;
		for ( int k = 0; k < 3; k++ ) {
			turns[i][k] *= joint.scale[k];
		}

		// parents come first, so they are done
		const size_t on = parent ? parent - skeleton : 0;
		if ( parent ) {
			places[i] = places[on] + ( made[i].t + joint.offset ) * turns[on];
			turns[i] = turns[i] * turns[on];
		} else {
			places[i] = made[i].t + joint.offset;
		}

		// a joint matrix has the axes in its columns
		joints[i].SetRotation( turns[i] );
		joints[i].SetTranslation( places[i] );
	}
}

/*
================
idGardenModel::Show
================
*/
void idGardenModel::Show( const idVec3 &origin, const idMat3 &axis ) {
	PoseToMatrices();

	const bool isSame = handle != -1 && origin == entity.origin
		&& axis == entity.axis
		&& std::ranges::equal(
			joints, shown, []( const idJointMat &a, const idJointMat &b ) {
				return a.Compare( b );
			} );
	if ( isSame ) {
		return;
	}

	shown = joints;
	entity.origin = origin;
	entity.axis = axis;

	if ( handle == -1 ) {
		handle = world->AddEntityDef( &entity );
	} else {
		world->UpdateEntityDef( handle, &entity );
	}
}

void idGardenModel::Hide() {
	if ( handle != -1 ) {
		world->FreeEntityDef( handle );
		handle = -1;
	}
}
