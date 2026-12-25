// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../renderer/ModelManager.h"
#include "../renderer/RenderWorld.h"

/*
==============================================================================

    Somebody with a skeleton has to stand somehow

    The renderer keeps nothing of a pose, so all entities of a class are one
    model.

==============================================================================
*/

struct hostFreeModel_t {
	void operator()( idRenderModel *model ) const {
		renderModelManager->FreeModel( model );
	}
};
using hostModel_t = std::unique_ptr<idRenderModel, hostFreeModel_t>;

class idHostPoses {
public:
	// Let an entity stand: in an animation that its class has for that, or as
	// its model was made. `joints` has to live as long as the entity
	void Pose( const idDict &args, renderEntity_t &entity,
		std::vector<idJointMat> &joints );

	void Clear() { models.clear(); }

private:
	std::map<std::string, hostModel_t> models; // by class and model

	idRenderModel *Find( const idDict &args, idRenderModel *model );
};
