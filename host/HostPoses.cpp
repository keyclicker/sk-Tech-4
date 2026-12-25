// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "HostPoses.h"

/*
================
idHostPoses::Find
================
*/
idRenderModel *idHostPoses::Find( const idDict &args, idRenderModel *model ) {
	const std::string className = args.GetString( "classname" );
	hostModel_t      &pose = models[className + "\n" + model->Name()];
	if ( pose ) {
		return pose.get();
	}

	for ( const char *name :
		{ args.GetString( "anim" ), "idle", "stand", "af_pose", "ik_pose" } ) {
		if ( name[0] ) {
			pose.reset( gameEdit->ANIM_CreateMeshForAnim(
				model, className.c_str(), name, 0, false ) );
		}
		if ( pose ) {
			return pose.get();
		}
	}
	return nullptr;
}

// the pose that it was made in
static std::vector<idJointMat> DefaultJoints( const idRenderModel &model ) {
	const int               num = model.NumJoints();
	const idMD5Joint       *skeleton = model.GetJoints();
	std::vector<idJointMat> joints( num );

	SIMDProcessor->ConvertJointQuatsToJointMats(
		joints.data(), model.GetDefaultPose(), num );
	for ( int i = 1; i < num; i++ ) {
		joints[i] *= joints[skeleton[i].parent - skeleton];
	}
	return joints;
}

void idHostPoses::Pose( const idDict &args, renderEntity_t &entity,
	std::vector<idJointMat> &joints ) {
	if ( entity.hModel->NumJoints() == 0 ) {
		return;
	}
	if ( idRenderModel *pose = Find( args, entity.hModel ) ) {
		entity.hModel = pose;
		return;
	}
	joints = DefaultJoints( *entity.hModel );
	entity.joints = joints.data();
	entity.numJoints = static_cast<int>( joints.size() );
}
