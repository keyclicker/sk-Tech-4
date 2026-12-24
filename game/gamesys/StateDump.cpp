#include "../../idlib/precompiled.h"

#include "../Game_local.h"
#include "EntityState.h"

/*
==============================================================================

    Text dump of the simulation

    Everything a change of the game code may move by accident, a line per
    fact, so that a diff of two dumps says what went differently. Floats
    have all their bits: two runs are the same only when the dumps are.

==============================================================================
*/

// JSON has the shortest decimal that reads as the float
static float ToFloat( const idJson &number ) {
	return static_cast<float>( number.GetNumber() );
}

/*
================
WriteFloats

A list of numbers was a vector of floats
================
*/
static void WriteFloats( idFile *file, const idJson &list ) {
	for ( const idJson &number : list.GetArray() ) {
		file->Printf( " %.9g", ToFloat( number ) );
	}
}

static void WriteVector( idFile *file, const char *name, const idJson &list ) {
	file->Printf( " %s", name );
	WriteFloats( file, list );
}

/*
================
WritePhysics

A line per body, an articulated figure has many
================
*/
static void WritePhysics( idFile *file, const idPhysics *physics ) {
	const idJson json = EntityState_Physics( physics );

	file->Printf( "\tphysics rest %d contacts %d contents 0x%x\n",
		physics->IsAtRest(), physics->GetNumContacts(),
		physics->GetContents() );

	int number = 0;
	for ( const idJson &body : json.Find( "bodies" )->GetArray() ) {
		const idJson::array_t &axis = body.Find( "axis" )->GetArray();

		file->Printf( "\tbody %d", number++ );
		WriteVector( file, "origin", *body.Find( "origin" ) );
		WriteVector( file, "axis", axis[0] );
		WriteVector( file, "", axis[1] );
		WriteVector( file, "", axis[2] );
		WriteVector( file, "linear", *body.Find( "velocity" ) );
		WriteVector( file, "angular", *body.Find( "angularVelocity" ) );
		file->Printf( "\n" );
	}
}

/*
================
WriteAnimations
================
*/
static void WriteAnimations( idFile *file, const idJson &animations ) {
	for ( const idJson &animation : animations.GetArray() ) {
		file->Printf( "\tanim %d %s since %d\n",
			(int)animation.Find( "channel" )->GetNumber(),
			animation.Find( "name" )->GetText().value().c_str(),
			(int)animation.Find( "since" )->GetNumber() );
	}
}

/*
================
WriteVariables

Of the script object
================
*/
static void WriteVariables( idFile *file, const idJson &variables ) {
	for ( const auto &[name, value] : variables.GetObject() ) {
		file->Printf( "\t\t%s", name.c_str() );

		if ( value.IsString() ) {
			file->Printf( " \"%s\"", value.GetText().value().c_str() );
		} else if ( value.IsArray() ) {
			WriteVector( file, "", value );
		} else if ( value.IsNumber() ) {
			file->Printf( " %.9g", ToFloat( value ) );
		} else if ( value.IsBool() ) {
			file->Printf( " %d", value.GetBool() ? 1 : 0 );
		} else {
			// as scripts have it, 0 is no entity
			const idJson *entity =
				value.IsObject() ? value.Find( "number" ) : nullptr;
			file->Printf( " %d", entity ? (int)entity->GetNumber() + 1 : 0 );
		}
		file->Printf( "\n" );
	}
}

/*
================
WriteEntity
================
*/
static void WriteEntity( idFile *file, idEntity *entity ) {
	const idJson json = EntityState_ToJson( entity );

	file->Printf( "entity %d %s %s\n", entity->entityNumber,
		entity->name.c_str(), entity->GetClassname() );
	file->Printf( "\thealth %d hidden %d think 0x%x args 0x%08x\n",
		entity->health, entity->IsHidden(), entity->thinkFlags,
		entity->spawnArgs.Checksum() );

	if ( const idJson *master = json.Find( "boundTo" ) ) {
		file->Printf( "\tbound to %s\n", master->GetText().value().c_str() );
	}

	WritePhysics( file, entity->GetPhysics() );

	if ( const idJson *animations = json.Find( "animations" ) ) {
		WriteAnimations( file, *animations );
	}

	if ( const idJson *state = json.Find( "player" ) ) {
		const idInventory &inventory =
			static_cast<const idPlayer *>( entity )->inventory;

		file->Printf( "\tview" );
		WriteFloats( file, *state->Find( "view" ) );
		file->Printf( "\n\tarmor %d weapons 0x%x ammo", inventory.armor,
			inventory.weapons );

		for ( const int ammo : inventory.ammo ) {
			file->Printf( " %d", ammo );
		}
		file->Printf( "\n" );
	}

	if ( const idJson *object = json.Find( "scriptObject" ) ) {
		file->Printf(
			"\tscriptobject %s\n", object->GetText().value().c_str() );
		WriteVariables( file, *json.Find( "script" ) );
	}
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
