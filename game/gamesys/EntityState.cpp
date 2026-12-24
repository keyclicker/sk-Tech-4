// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include "../Game_local.h"
#include "EntityState.h"

// a name that is a key of an object
static std::string KeyName( const char *text ) {
	return Latin1ToUTF8( text );
}

static idJson AnglesToJson( const idAngles &angles ) {
	return idJson::Array( { angles.pitch, angles.yaw, angles.roll } );
}

/*
================
AnimationsToJson
================
*/
static idJson AnimationsToJson( idAnimator *animator ) {
	idJson list = idJson::Array();

	for ( int i = 0; i < ANIM_NumAnimChannels; i++ ) {
		const idAnimBlend *blend = animator->CurrentAnim( i );

		if ( blend->AnimFullName()[0] ) {
			list.Append( idJson::Object( {
				{ "channel", i },
				{ "name", blend->AnimFullName() },
				{ "since", blend->GetStartTime() },
			} ) );
		}
	}
	return list;
}

/*
================
VariableToJson

An entity is its number and name
================
*/
static idJson VariableToJson( etype_t type, const byte *data ) {
	switch ( type ) {
		case ev_string: return reinterpret_cast<const char *>( data );
		case ev_float: return ReadValue<float>( data );
		case ev_vector: return ReadValue<idVec3>( data );
		case ev_boolean: return ReadValue<int>( data ) != 0;

		case ev_entity:
		case ev_object: {
			// 0 is no entity
			const int       number = ReadValue<int>( data ) - 1;
			const idEntity *entity = number >= 0 && number < MAX_GENTITIES
				? gameLocal.entities[number]
				: nullptr;

			if ( number < 0 ) {
				return {};
			}
			return idJson::Object( {
				{ "number", number },
				{ "name", entity ? idJson( entity->name ) : idJson() },
			} );
		}

		default: return ReadValue<int>( data );
	}
}

/*
================
VariablesToJson

Those of the object and of its base classes
================
*/
static idJson VariablesToJson( const idScriptObject &object ) {
	idJson variables = idJson::Object();

	const idTypeDef *type = object.GetTypeDef();
	for ( ; type && type != &type_object; type = type->SuperClass() ) {
		for ( int i = 0; i < type->NumParameters(); i++ ) {
			const char   *name = type->GetParmName( i );
			const etype_t fieldType =
				type->GetParmType( i )->FieldType()->Type();

			if ( const byte *data = object.GetVariable( name, fieldType ) ) {
				variables.Set(
					KeyName( name ), VariableToJson( fieldType, data ) );
			}
		}
	}
	return variables;
}

/*
================
MoverToJson

A door says it in the words of a door
================
*/
static idJson MoverToJson( idMover_Binary *mover ) {
	const bool  isDoor = mover->IsType( idDoor::Type );
	const char *state = "";

	switch ( mover->GetMoverState() ) {
		case MOVER_POS1: state = isDoor ? "closed" : "start"; break;
		case MOVER_1TO2: state = isDoor ? "opening" : "leaving"; break;
		case MOVER_POS2: state = isDoor ? "open" : "end"; break;
		case MOVER_2TO1: state = isDoor ? "closing" : "returning"; break;
	}

	idJson json = idJson::Object( {
		{ "state", state },
		{ "blocked", mover->IsBlocked() },
	} );
	if ( isDoor ) {
		json.Set( "locked", static_cast<idDoor *>( mover )->IsLocked() != 0 );
	}
	return json;
}

/*
================
LightToJson
================
*/
static idJson LightToJson( const idLight *light ) {
	const renderLight_t &render = light->GetRenderLight();

	return idJson::Object( {
		{ "on", light->GetLevel() > 0 },
		{ "level", light->GetLevel() },
		{ "color",
			idVec3( render.shaderParms[SHADERPARM_RED],
				render.shaderParms[SHADERPARM_GREEN],
				render.shaderParms[SHADERPARM_BLUE] ) },
		{ "radius", render.lightRadius },
	} );
}

/*
================
PlayerToJson
================
*/
static idJson PlayerToJson( idPlayer *player ) {
	const idInventory &inventory = player->inventory;

	idJson weapons = idJson::Array();
	for ( int i = 0; i < MAX_WEAPONS; i++ ) {
		if ( inventory.weapons & ( 1 << i ) ) {
			weapons.Append( player->GetWeaponInSlot( i ) );
		}
	}

	idJson ammo = idJson::Object();
	for ( int i = 1; i < AMMO_NUMTYPES; i++ ) {
		if ( inventory.ammo[i] ) {
			ammo.Set( KeyName( idWeapon::GetAmmoNameForNum( i ) ),
				inventory.ammo[i] );
		}
	}

	return idJson::Object( {
		{ "view", AnglesToJson( player->viewAngles ) },
		{ "eye", player->GetEyePosition() },
		{ "onGround", player->AI_ONGROUND != 0 },
		{ "armor", inventory.armor },
		{ "weapon", player->GetCurrentWeapon() },
		{ "weapons", weapons },
		{ "ammo", ammo },
	} );
}

/*
================
EntityState_Physics
================
*/
idJson EntityState_Physics( const idPhysics *physics ) {
	idJson bodies = idJson::Array();

	for ( int i = 0; i < physics->GetNumClipModels(); i++ ) {
		const idMat3 &axis = physics->GetAxis( i );

		bodies.Append( idJson::Object( {
			{ "origin", physics->GetOrigin( i ) },
			{ "axis", idJson::Array( { axis[0], axis[1], axis[2] } ) },
			{ "velocity", physics->GetLinearVelocity( i ) },
			{ "angularVelocity", physics->GetAngularVelocity( i ) },
		} ) );
	}

	return idJson::Object( {
		{ "atRest", physics->IsAtRest() },
		{ "contacts", physics->GetNumContacts() },
		{ "contents", physics->GetContents() },
		{ "bodies", bodies },
	} );
}

/*
================
EntityState_Summary
================
*/
idJson EntityState_Summary( idEntity *entity ) {
	return idJson::Object( {
		{ "name", entity->name },
		{ "number", entity->entityNumber },
		{ "class", entity->GetEntityDefName() },
		{ "type", entity->GetClassname() },
		{ "origin", entity->GetPhysics()->GetOrigin() },
		{ "health", entity->health },
		{ "hidden", entity->IsHidden() },
	} );
}

/*
================
EntityState_ToJson
================
*/
idJson EntityState_ToJson( idEntity *entity ) {
	const idPhysics *physics = entity->GetPhysics();
	const idBounds  &bounds = physics->GetAbsBounds();
	idJson           json = EntityState_Summary( entity );

	json.Set( "angles", AnglesToJson( physics->GetAxis().ToAngles() ) );
	json.Set( "velocity", physics->GetLinearVelocity() );
	json.Set( "bounds",
		idJson::Object( { { "min", bounds[0] }, { "max", bounds[1] } } ) );
	if ( const idEntity *master = entity->GetBindMaster() ) {
		json.Set( "boundTo", master->name );
	}

	if ( entity->IsType( idLight::Type ) ) {
		json.Set( "light", LightToJson( static_cast<idLight *>( entity ) ) );
	}
	if ( entity->IsType( idMover_Binary::Type ) ) {
		json.Set( entity->IsType( idDoor::Type ) ? "door" : "mover",
			MoverToJson( static_cast<idMover_Binary *>( entity ) ) );
	}
	if ( entity->IsType( idAnimatedEntity::Type ) ) {
		json.Set( "animations", AnimationsToJson( entity->GetAnimator() ) );
	}
	if ( entity->IsType( idActor::Type ) ) {
		json.Set( "state", static_cast<idActor *>( entity )->GetScriptState() );
	}
	if ( entity->IsType( idPlayer::Type ) ) {
		json.Set( "player", PlayerToJson( static_cast<idPlayer *>( entity ) ) );
	}

	if ( entity->scriptObject.HasObject() ) {
		json.Set( "scriptObject", entity->scriptObject.GetTypeName() );
		json.Set( "script", VariablesToJson( entity->scriptObject ) );
	}

	idJson spawnArgs = idJson::Object();
	for ( int i = 0; i < entity->spawnArgs.GetNumKeyVals(); i++ ) {
		const idKeyValue *pair = entity->spawnArgs.GetKeyVal( i );
		spawnArgs.Set( KeyName( pair->GetKey() ), pair->GetValue() );
	}
	json.Set( "spawnArgs", std::move( spawnArgs ) );
	return json;
}
