#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../Game_local.h"

/*
==============================================================================

    Text dump of the simulation

    Everything a change of the game code may move by accident, a line per
    fact, so that a diff of two dumps says what went differently. Floats
    have all their bits: two runs are the same only when the dumps are.

==============================================================================
*/

/*
================
WriteVector
================
*/
static void WriteVector( idFile *file, const char *name, const idVec3 &v ) {
	file->Printf( " %s %.9g %.9g %.9g", name, v.x, v.y, v.z );
}

/*
================
WritePhysics

A line per body, an articulated figure has many
================
*/
static void WritePhysics( idFile *file, const idPhysics *physics ) {
	file->Printf( "\tphysics rest %d contacts %d contents 0x%x\n",
		physics->IsAtRest(), physics->GetNumContacts(),
		physics->GetContents() );

	for ( int i = 0; i < physics->GetNumClipModels(); i++ ) {
		const idMat3 &axis = physics->GetAxis( i );

		file->Printf( "\tbody %d", i );
		WriteVector( file, "origin", physics->GetOrigin( i ) );
		WriteVector( file, "axis", axis[0] );
		WriteVector( file, "", axis[1] );
		WriteVector( file, "", axis[2] );
		WriteVector( file, "linear", physics->GetLinearVelocity( i ) );
		WriteVector( file, "angular", physics->GetAngularVelocity( i ) );
		file->Printf( "\n" );
	}
}

/*
================
WriteAnimations
================
*/
static void WriteAnimations( idFile *file, idAnimator *animator ) {
	for ( int i = 0; i < ANIM_NumAnimChannels; i++ ) {
		const idAnimBlend *blend = animator->CurrentAnim( i );

		if ( blend->AnimFullName()[0] ) {
			file->Printf( "\tanim %d %s since %d\n", i, blend->AnimFullName(),
				blend->GetStartTime() );
		}
	}
}

/*
================
WriteScriptObject

The variables of the object and of its base classes
================
*/
static void WriteScriptObject( idFile *file, const idScriptObject &object ) {
	if ( !object.HasObject() ) {
		return;
	}

	file->Printf( "\tscriptobject %s\n", object.GetTypeName() );

	const idTypeDef *type = object.GetTypeDef();
	for ( ; type && type != &type_object; type = type->SuperClass() ) {
		for ( int i = 0; i < type->NumParameters(); i++ ) {
			const char   *name = type->GetParmName( i );
			const etype_t fieldType =
				type->GetParmType( i )->FieldType()->Type();
			const byte *data = object.GetVariable( name, fieldType );

			if ( !data ) {
				continue;
			}

			switch ( fieldType ) {
				case ev_string:
					file->Printf( "\t\t%s \"%s\"\n", name,
						reinterpret_cast<const char *>( data ) );
					break;
				case ev_float:
					file->Printf( "\t\t%s %.9g\n", name,
						*reinterpret_cast<const float *>( data ) );
					break;
				case ev_vector:
					file->Printf( "\t\t%s", name );
					WriteVector(
						file, "", *reinterpret_cast<const idVec3 *>( data ) );
					file->Printf( "\n" );
					break;
				default:
					file->Printf( "\t\t%s %d\n", name,
						*reinterpret_cast<const int *>( data ) );
					break;
			}
		}
	}
}

/*
================
WriteEntity
================
*/
static void WriteEntity( idFile *file, idEntity *entity ) {
	file->Printf( "entity %d %s %s\n", entity->entityNumber,
		entity->name.c_str(), entity->GetClassname() );
	file->Printf( "\thealth %d hidden %d think 0x%x args 0x%08x\n",
		entity->health, entity->IsHidden(), entity->thinkFlags,
		entity->spawnArgs.Checksum() );

	if ( const idEntity *master = entity->GetBindMaster() ) {
		file->Printf( "\tbound to %s\n", master->name.c_str() );
	}

	WritePhysics( file, entity->GetPhysics() );

	if ( entity->IsType( idAnimatedEntity::Type ) ) {
		WriteAnimations( file, entity->GetAnimator() );
	}

	if ( entity->IsType( idPlayer::Type ) ) {
		const idPlayer *player = static_cast<const idPlayer *>( entity );
		const idAngles &angles = player->viewAngles;

		file->Printf(
			"\tview %.9g %.9g %.9g\n", angles.pitch, angles.yaw, angles.roll );
		file->Printf( "\tarmor %d weapons 0x%x ammo", player->inventory.armor,
			player->inventory.weapons );

		for ( const int ammo : player->inventory.ammo ) {
			file->Printf( " %d", ammo );
		}
		file->Printf( "\n" );
	}

	WriteScriptObject( file, entity->scriptObject );
}

/*
================
Cmd_DumpGameState_f
================
*/
void Cmd_DumpGameState_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		gameLocal.Printf( "usage: dumpGameState <file>\n" );
		return;
	}

	idFile *file = fileSystem->OpenFileWrite( args.Argv( 1 ) );
	if ( !file ) {
		gameLocal.Warning( "couldn't write %s", args.Argv( 1 ) );
		return;
	}

	file->Printf( "map %s time %d frame %d\n", gameLocal.GetMapName(),
		gameLocal.time, gameLocal.framenum );

	const idList<idThread *> &threads = idThread::GetThreads();
	for ( int i = 0; i < threads.Num(); i++ ) {
		file->Printf( "thread %d %s\n", threads[i]->GetThreadNum(),
			threads[i]->GetThreadName() );
	}

	for ( idEntity *entity : gameLocal.entities ) {
		if ( entity ) {
			WriteEntity( file, entity );
		}
	}

	// last, an entity that is different says more about what went wrong
	file->Printf( "random 0x%08x\n", gameLocal.random.GetSeed() );
	file->Printf( "globals 0x%08x\n", gameLocal.program.VariablesChecksum() );

	fileSystem->CloseFile( file );
}
