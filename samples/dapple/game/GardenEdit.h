// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class idGardenGame;

/*
==============================================================================

    The game as tools see it

    The compiler of maps and the editor ask how an entity looks and how it
    shines, and sk4 asks about the running game. The rest is about what this
    game doesn't have: animations in files, ragdolls, a player with eyes, a map
    that is changed while it is played.

==============================================================================
*/

class idGardenEdit final : public idGameEdit {
public:
	explicit idGardenEdit( idGardenGame &game ) : game( game ) {}

	void ParseSpawnArgsToRenderLight(
		const idDict *args, renderLight_t *renderLight ) override;
	void ParseSpawnArgsToRenderEntity(
		const idDict *args, renderEntity_t *renderEntity ) override;
	void ParseSpawnArgsToRefSound(
		const idDict *, refSound_t *sound ) override {
		*sound = {};
	}
	const idDict *FindEntityDefDict(
		const char *name, bool makeDefault ) const override;
	void HandleRequest(
		const char *operation, const char *parms, idStr &answer ) override;

	// models
	idRenderModel *ANIM_GetModelFromEntityDef( const char *classname ) override;
	const idVec3 &ANIM_GetModelOffsetFromEntityDef( const char * ) override {
		return vec3_origin;
	}
	idRenderModel *ANIM_GetModelFromEntityDef( const idDict *args ) override;
	idRenderModel *ANIM_GetModelFromName( const char *name ) override;

	// animations
	const idMD5Anim *ANIM_GetAnimFromEntityDef(
		const char *, const char * ) override {
		return nullptr;
	}
	int ANIM_GetNumAnimsFromEntityDef( const idDict * ) override { return 0; }
	const char *ANIM_GetAnimNameFromEntityDef( const idDict *, int ) override {
		return "";
	}
	const idMD5Anim *ANIM_GetAnim( const char * ) override { return nullptr; }
	int ANIM_GetLength( const idMD5Anim * ) override { return 0; }
	int ANIM_GetNumFrames( const idMD5Anim * ) override { return 0; }
	void ANIM_CreateAnimFrame( const idRenderModel *, const idMD5Anim *, int,
		idJointMat *, int, const idVec3 &, bool ) override {}
	idRenderModel *ANIM_CreateMeshForAnim(
		idRenderModel *, const char *, const char *, int, bool ) override {
		return nullptr;
	}

	// ragdolls
	bool AF_SpawnEntity( const char * ) override { return false; }
	void AF_UpdateEntities( const char * ) override {}
	void AF_UndoChanges() override {}
	idRenderModel *AF_CreateMesh(
		const idDict &, idVec3 &, idMat3 &, bool & ) override {
		return nullptr;
	}

	// entities of the running game
	void ClearEntitySelection() override {}
	int GetSelectedEntities( idEntity *[], int ) override { return 0; }
	void AddSelectedEntity( idEntity * ) override {}
	void TriggerSelected() override {}
	void SpawnEntityDef( const idDict &, idEntity **entity ) override {
		*entity = nullptr;
	}
	idEntity *FindEntity( const char * ) const override { return nullptr; }
	const char *GetUniqueEntityName( const char *classname ) const override {
		return classname;
	}
	void EntityGetOrigin( idEntity *, idVec3 &origin ) const override {
		origin.Zero();
	}
	void EntityGetAxis( idEntity *, idMat3 &axis ) const override {
		axis.Identity();
	}
	void EntitySetOrigin( idEntity *, const idVec3 & ) override {}
	void EntitySetAxis( idEntity *, const idMat3 & ) override {}
	void EntityTranslate( idEntity *, const idVec3 & ) override {}
	const idDict *EntityGetSpawnArgs( idEntity * ) const override {
		return nullptr;
	}
	void EntityUpdateChangeableSpawnArgs(
		idEntity *, const idDict * ) override {}
	void EntityChangeSpawnArgs( idEntity *, const idDict * ) override {}
	void EntityUpdateVisuals( idEntity * ) override {}
	void EntitySetModel( idEntity *, const char * ) override {}
	void EntityStopSound( idEntity * ) override {}
	void EntityDelete( idEntity * ) override {}
	void EntitySetColor( idEntity *, const idVec3 ) override {}

	// a player
	bool PlayerIsValid() const override { return false; }
	void PlayerGetOrigin( idVec3 &origin ) const override { origin.Zero(); }
	void PlayerGetAxis( idMat3 &axis ) const override { axis.Identity(); }
	void PlayerGetViewAngles( idAngles &angles ) const override {
		angles.Zero();
	}
	void PlayerGetDeltaViewAngles( idAngles &angles ) const override {
		angles.Zero();
	}
	void PlayerGetEyePosition( idVec3 &eye ) const override { eye.Zero(); }

	// the map of the running game
	const idDict *MapGetEntityDict( const char * ) const override {
		return nullptr;
	}
	void MapSave( const char * ) const override {}
	void MapSetEntityKeyVal(
		const char *, const char *, const char * ) const override {}
	void MapCopyDictToEntity( const char *, const idDict * ) const override {}
	int MapGetUniqueMatchingKeyVals(
		const char *, const char *[], const int ) const override {
		return 0;
	}
	void MapAddEntity( const idDict * ) const override {}
	int MapGetEntitiesMatchingClassWithString(
		const char *, const char *, const char *[], const int ) const override {
		return 0;
	}
	void MapRemoveEntity( const char * ) const override {}
	void MapEntityTranslate( const char *, const idVec3 & ) const override {}

private:
	idGardenGame &game;
};
