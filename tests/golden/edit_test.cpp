#include "../../idlib/precompiled.h"

#include "../../framework/KeyInput.h"
#include "../../game/Game.h"

#include "Golden.h"

/*
==============================================================================

    Editing in the game: the commands that write the level back to its map,
    and picking an entity with g_editEntityMode

==============================================================================
*/

/*
================
PlayCopy

Plays a copy of rooms.map, the original stays as it is for the other tests.
With a region, only that part of the map: rooms without one of its lights.
================
*/
static void PlayCopy( const char *name, bool withRegion ) {
	idMapFile map;
	CHECK( map.Parse( "maps/rooms", true ) );
	CHECK( map.Write( va( "maps/%s", name ), ".map" ) );

	if ( withRegion ) {
		map.RemoveEntity( map.FindEntity( "light_2" ) );
		CHECK( map.Write( va( "maps/%s", name ), ".reg" ) );
	}

	// without the extension dmap deletes the region
	idGolden::CompileMap( withRegion ? va( "%s.reg", name ) : name );
	idGolden::ChangeMap( va( "map %s\n", name ) );
	idGolden::Frames( 1 );
	CHECK( gameEdit->FindEntity( "light_1" ) );
	CHECK_EQ( gameEdit->FindEntity( "light_2" ) == nullptr, withRegion );
}

/*
================
CountEntities
================
*/
static int CountEntities( const idMapFile &map, const char *name ) {
	int count = 0;

	for ( int i = 0; i < map.GetNumEntities(); i++ ) {
		const idDict &epairs = map.GetEntity( i )->epairs;
		count += idStr::Icmp( epairs.GetString( "name" ), name ) == 0;
	}
	return count;
}

/*
================
edit.saveRegion

A command that saves writes the whole map, though a region of it is played
================
*/
TEST( edit, saveRegion ) {
	PlayCopy( "part", true );
	idGolden::Frames( 120 );

	const idStr region = idGolden::ReadFile( "maps/part.reg" );
	const idStr whole = idGolden::ReadFile( "maps/part.map" );

	for ( const char *command :
		{ "saveLights", "saveMoveables", "saveRagdolls", "saveParticles" } ) {
		fileSystem->WriteFile( "maps/part.map", whole.c_str(), whole.Length() );
		idGolden::Command( command );

		idMapFile before, after;
		CHECK( before.Parse( "maps/rooms", true ) );
		CHECK( after.Parse( "maps/part", true ) );
		CHECK_EQ( after.GetNumEntities(), before.GetNumEntities() );
		CHECK_EQ( after.GetGeometryCRC(), before.GetGeometryCRC() );
		CHECK_EQ( CountEntities( after, "light_2" ), 1 );
	}

	gameEdit->MapSetEntityKeyVal( "light_2", "color", "1 0 0" );
	gameEdit->MapSave();
	CHECK( idGolden::ReadFile( "maps/part.map" ).Find( "\"1 0 0\"" ) >= 0 );

	// the region is not touched, and still what is played
	CHECK_SAME_TEXT( idGolden::ReadFile( "maps/part.reg" ), region );
	idGolden::ChangeMap( "map part\n" );
	CHECK( gameEdit->FindEntity( "light_2" ) == nullptr );
}

/*
================
edit.saveRegionWithoutMap
================
*/
TEST( edit, saveRegionWithoutMap ) {
	PlayCopy( "lost", true );
	fileSystem->RemoveFile( "maps/lost.map" );

	idGolden::Command( "saveLights" );
	idGolden::Command( "testPointLight 100" );
	idGolden::Command( "clearLights" );
	CHECK( idGolden::ReadFile( "maps/lost.map" ).Find( "no file" ) == 0 );
	CHECK( gameEdit->FindEntity( "light_1" ) == nullptr );
}

/*
================
edit.localizeRegion

It writes maps too, and nobody has to play them
================
*/
TEST( edit, localizeRegion ) {
	const idStr rules = "light { text }\n";
	fileSystem->WriteFile( "map_localize.cfg", rules.c_str(), rules.Length() );

	idMapFile map;
	CHECK( map.Parse( "maps/rooms", true ) );
	map.FindEntity( "light_1" )->epairs.Set( "text", "to be translated" );
	CHECK( map.Write( "maps/text", ".map" ) );
	map.RemoveEntity( map.FindEntity( "light_2" ) );
	CHECK( map.Write( "maps/text", ".reg" ) );

	idGolden::Command( "localizeMaps all maps/text.map" );

	CHECK( map.Parse( "maps/text", true ) );
	CHECK( map.FindEntity( "light_2" ) );
	const idDict &light = map.FindEntity( "light_1" )->epairs;
	CHECK_EQ( idStr( light.GetString( "text" ) ).Find( "#str_" ), 0 );
}

/*
================
edit.saveLights

Only what is not in the map or in the entityDef already
================
*/
TEST( edit, saveLights ) {
	PlayCopy( "lights", false );

	const idStr before = idGolden::ReadFile( "maps/lights.map" );
	idGolden::Command( "saveLights" );
	CHECK_SAME_TEXT( idGolden::ReadFile( "maps/lights.map" ), before );

	idDict changes;
	changes.Set( "color", "0 1 0" );
	gameEdit->EntityChangeSpawnArgs(
		gameEdit->FindEntity( "light_1" ), &changes );
	idGolden::Command( "saveLights" );

	idMapFile map;
	CHECK( map.Parse( "maps/lights" ) );
	const idDict &light = map.FindEntity( "light_1" )->epairs;
	CHECK_EQ( idStr( light.GetString( "color" ) ), idStr( "0 1 0" ) );
	CHECK( !light.FindKey( "spawnclass" ) );
}

/*
================
edit.saveNewLights

They get names nothing has, in the game or in the part of the map that is not
played, and saving again changes nothing
================
*/
TEST( edit, saveNewLights ) {
	PlayCopy( "new", true );

	idGolden::Command( "testPointLight 100" );
	idGolden::Command( "testPointLight 200" );
	idGolden::Command( "saveLights" );

	const idStr saved = idGolden::ReadFile( "maps/new.map" );
	idGolden::Command( "saveLights" );
	CHECK_SAME_TEXT( idGolden::ReadFile( "maps/new.map" ), saved );

	idMapFile before, after;
	CHECK( before.Parse( "maps/rooms", true ) );
	CHECK( after.Parse( "maps/new", true ) );
	CHECK_EQ( after.GetNumEntities(), before.GetNumEntities() + 2 );

	for ( int i = 1; i < after.GetNumEntities(); i++ ) {
		CHECK_EQ( CountEntities(
					  after, after.GetEntity( i )->epairs.GetString( "name" ) ),
			1 );
	}
}

/*
================
Pick

Fires at an entity from the west, 64 units away. Returns the name of what the
game selects.
================
*/
static idStr Pick( int mode, const char *target ) {
	idVec3 origin;
	gameEdit->EntityGetOrigin( gameEdit->FindEntity( target ), origin );
	idGolden::Command(
		va( "setviewpos %f %f %f 0\n", origin.x - 64.0f, origin.y, origin.z ) );
	idGolden::Command( va( "g_editEntityMode %d\n", mode ) );

	// the next pick is possible after a while
	idGolden::Frames( 30 );
	gameEdit->ClearEntitySelection();
	idGolden::Key( K_CTRL, true );
	idGolden::Frames( 2 );
	idGolden::Key( K_CTRL, false );
	idGolden::Frames( 1 );
	idGolden::Command( "g_editEntityMode 0\n" );

	idEntity *selected;
	if ( !gameEdit->GetSelectedEntities( &selected, 1 ) ) {
		return "";
	}
	return gameEdit->EntityGetSpawnArgs( selected )->GetString( "name" );
}

/*
================
edit.pick

A ragdoll is a class derived from the articulated figure, and everything is
derived from the entity
================
*/
TEST( edit, pick ) {
	idGolden::Command( "bind CTRL _attack" );
	idGolden::PlayMap( "rooms" );
	idGolden::Command( "noclip" );

	CHECK_EQ( Pick( 1, "light_1" ), idStr( "light_1" ) );
	CHECK_EQ( Pick( 3, "ragdoll" ), idStr( "ragdoll" ) );
	CHECK_EQ( Pick( 6, "platform" ), idStr( "platform" ) );
	CHECK_EQ( Pick( 7, "light_1" ), idStr( "light_1" ) );

	// a monster has a pose to edit once it is dead
	CHECK_EQ( Pick( 5, "walker_1" ), idStr( "walker_1" ) );
	CHECK_EQ( Pick( 3, "walker_1" ), idStr( "" ) );
	idGolden::Frames( 600 );
	CHECK_EQ( Pick( 3, "walker_1" ), idStr( "walker_1" ) );

	idGolden::Command( "noclip" );
}
