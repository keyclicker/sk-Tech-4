/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#pragma once

#include <memory>
#include <type_traits>

/*
==============================================================================

    Local implementation of the public game interface.

==============================================================================
*/

#define LAGO_IMG_WIDTH  64
#define LAGO_IMG_HEIGHT 64
#define LAGO_WIDTH      64
#define LAGO_HEIGHT     44
#define LAGO_MATERIAL   "textures/sfx/lagometer"
#define LAGO_IMAGE      "textures/sfx/lagometer.tga"

extern idRenderWorld *gameRenderWorld;
extern idSoundWorld  *gameSoundWorld;

// the "gameversion" client command will print this plus compile date
#define GAME_VERSION "baseDOOM-1"

// classes used by idGameLocal
class idEntity;
class idActor;
class idPlayer;
class idCamera;
class idWorldspawn;
class idTestModel;
class idAAS;
class idAI;
class idSmokeParticles;
class idEntityFx;
class idTypeInfo;
class idProgram;
class idThread;
class idEditEntities;
class idLocationEntity;

#define MAX_CLIENTS          32
#define GENTITYNUM_BITS      12
#define MAX_GENTITIES        ( 1 << GENTITYNUM_BITS )
#define ENTITYNUM_NONE       ( MAX_GENTITIES - 1 )
#define ENTITYNUM_WORLD      ( MAX_GENTITIES - 2 )
#define ENTITYNUM_MAX_NORMAL ( MAX_GENTITIES - 2 )

//============================================================================

void gameError( const char *fmt, ... );

// Zero all bytes of a struct or an array, the padding too: the renderer looks
// for changes in its entities and lights with memcmp, and "= {}" may leave
// what was in the padding
template<class type>
ID_INLINE void ClearStruct( type &data ) {
	static_assert(
		std::is_trivially_destructible_v<type> && !std::is_polymorphic_v<type>,
		"the struct has members that a memset breaks" );
	memset( static_cast<void *>( &data ), 0, sizeof( data ) );
}

#include "gamesys/Event.h"
#include "gamesys/Class.h"
#include "gamesys/SysCvar.h"
#include "gamesys/SysCmds.h"
#include "gamesys/SaveGame.h"
#include "gamesys/DebugGraph.h"

#include "script/Script_Program.h"

#include "anim/Anim.h"

#include "ai/AAS.h"

#include "physics/Clip.h"
#include "physics/Push.h"

#include "Pvs.h"
#include "MultiplayerGame.h"

//============================================================================

const int MAX_GAME_MESSAGE_SIZE = 8192;
const int MAX_ENTITY_STATE_SIZE = 512;
const int ENTITY_PVS_SIZE = ( ( MAX_GENTITIES + 31 ) >> 5 );
const int NUM_RENDER_PORTAL_BITS = idMath::BitsForInteger( PS_BLOCK_ALL );

// What an entity wrote into a snapshot. The next one holds only what changed
// against this.
struct entityState_t {
	int            entityNumber;
	idBitMsg       state;
	byte           stateBuf[MAX_ENTITY_STATE_SIZE];
	entityState_t *next;
};

// A snapshot that was sent to a client, or received by it: the states of the
// entities it contains, and which entities the client knows.
struct snapshot_t {
	int            sequence;
	entityState_t *firstEntityState;
	int            pvs[ENTITY_PVS_SIZE];
	snapshot_t    *next;
};

const int MAX_EVENT_PARAM_SIZE = 128;

// An event of an entity on its way over the network. The spawn id says if the
// entity still is the one that was meant.
struct entityNetEvent_t {
	int               spawnId;
	int               event;
	int               time;
	int               paramsSize;
	byte              paramsBuf[MAX_EVENT_PARAM_SIZE];
	entityNetEvent_t *next;
	entityNetEvent_t *prev;
};

enum {
	GAME_RELIABLE_MESSAGE_INIT_DECL_REMAP,
	GAME_RELIABLE_MESSAGE_REMAP_DECL,
	GAME_RELIABLE_MESSAGE_SPAWN_PLAYER,
	GAME_RELIABLE_MESSAGE_DELETE_ENT,
	GAME_RELIABLE_MESSAGE_CHAT,
	GAME_RELIABLE_MESSAGE_TCHAT,
	GAME_RELIABLE_MESSAGE_SOUND_EVENT,
	GAME_RELIABLE_MESSAGE_SOUND_INDEX,
	GAME_RELIABLE_MESSAGE_DB,
	GAME_RELIABLE_MESSAGE_KILL,
	GAME_RELIABLE_MESSAGE_DROPWEAPON,
	GAME_RELIABLE_MESSAGE_RESTART,
	GAME_RELIABLE_MESSAGE_SERVERINFO,
	GAME_RELIABLE_MESSAGE_TOURNEYLINE,
	GAME_RELIABLE_MESSAGE_CALLVOTE,
	GAME_RELIABLE_MESSAGE_CASTVOTE,
	GAME_RELIABLE_MESSAGE_STARTVOTE,
	GAME_RELIABLE_MESSAGE_UPDATEVOTE,
	GAME_RELIABLE_MESSAGE_PORTALSTATES,
	GAME_RELIABLE_MESSAGE_PORTAL,
	GAME_RELIABLE_MESSAGE_VCHAT,
	GAME_RELIABLE_MESSAGE_STARTSTATE,
	GAME_RELIABLE_MESSAGE_MENU,
	GAME_RELIABLE_MESSAGE_WARMUPTIME,
	GAME_RELIABLE_MESSAGE_EVENT
};

enum gameState_t {
	GAMESTATE_UNINITIALIZED, // prior to Init being called
	GAMESTATE_NOMAP,         // no map loaded
	GAMESTATE_STARTUP,       // inside InitFromNewMap().  spawning map entities.
	GAMESTATE_ACTIVE,        // normal gameplay
	GAMESTATE_SHUTDOWN       // inside MapShutdown().  clearing memory.
};

struct spawnSpot_t {
	idEntity *ent;
	int       dist;
#ifdef _D3XP
	int team;
#endif
};

//============================================================================

// Network events in the order of their game time. The server and a client both
// have one, to run each event in its frame.
class idEventQueue {
public:
	enum outOfOrderBehaviour_t {
		OUTOFORDER_IGNORE,
		OUTOFORDER_DROP,
		OUTOFORDER_SORT
	};

	idEventQueue() : start( nullptr ), end( nullptr ) {}

	entityNetEvent_t *Alloc();
	void Free( entityNetEvent_t *event );
	void Shutdown();

	void Init();
	void Enqueue( entityNetEvent_t *event, outOfOrderBehaviour_t oooBehaviour );
	entityNetEvent_t *Dequeue();
	entityNetEvent_t *RemoveLast();

	entityNetEvent_t *Start() { return start; }

private:
	entityNetEvent_t                  *start;
	entityNetEvent_t                  *end;
	idBlockAlloc<entityNetEvent_t, 32> eventAllocator;
};

//============================================================================

// A safe reference to an entity: it reads as NULL when the entity was removed,
// even if its slot has a new one. It stores no pointer but the number of the
// slot and a spawn count, so it can be sent over the network.
template<class type>
class idEntityPtr {
public:
	idEntityPtr();

	// save games
	// archives object for save game file
	void Save( idSaveGame *savefile ) const;

	// unarchives object from save game file
	void Restore( idRestoreGame *savefile );

	idEntityPtr<type> &operator=( type *ent );

	// synchronize entity pointers over the network
	int GetSpawnId() const { return spawnId; }
	bool SetSpawnId( int id );
	bool UpdateSpawnId();

	bool IsValid() const;
	type *GetEntity() const;
	int GetEntityNum() const;

private:
	int spawnId;
};

#ifdef _D3XP
// One of the two clocks of the expansion. They differ while Hell Time slows the
// world down and not the player.
struct timeState_t {
	int time;
	int previousTime;
	int msec;
	int framenum;
	int realClientTime;

	void Set( int t, int pt, int ms, int f, int rct ) {
		time = t;
		previousTime = pt;
		msec = ms;
		framenum = f;
		realClientTime = rct;
	};
	void Get( int &t, int &pt, int &ms, int &f, int &rct ) {
		t = time;
		pt = previousTime;
		ms = msec;
		f = framenum;
		rct = realClientTime;
	};
	void Save( idSaveGame *savefile ) const {
		savefile->WriteInt( time );
		savefile->WriteInt( previousTime );
		savefile->WriteInt( msec );
		savefile->WriteInt( framenum );
		savefile->WriteInt( realClientTime );
	}
	void Restore( idRestoreGame *savefile ) {
		savefile->ReadInt( time );
		savefile->ReadInt( previousTime );
		savefile->ReadInt( msec );
		savefile->ReadInt( framenum );
		savefile->ReadInt( realClientTime );
	}
	void Increment() {
		framenum++;
		previousTime = time;
		time += msec;
		realClientTime = time;
	};
};

enum slowmoState_t {
	SLOWMO_STATE_OFF,
	SLOWMO_STATE_RAMPUP,
	SLOWMO_STATE_ON,
	SLOWMO_STATE_RAMPDOWN
};
#endif

//============================================================================

// The game itself, there is one: gameLocal. It owns the entities of the level,
// the script program, collision detection, PVS and AAS, runs the frames and
// loads and saves.
//
// The clock is in milliseconds. "time" is when the current frame takes place,
// and a frame always is "msec" long, no matter how long it took to compute.
class idGameLocal : public idGame {
public:
	idDict      serverInfo; // all the tunable parameters, like numclients, etc
	int         numClients; // pulled from serverInfo and verified
	idDict      userInfo[MAX_CLIENTS]; // client specific settings
	usercmd_t   usercmds[MAX_CLIENTS]; // client input commands
	idDict      persistentPlayerInfo[MAX_CLIENTS];
	idEntity   *entities[MAX_GENTITIES]; // index to entities
	int         spawnIds[MAX_GENTITIES]; // for use in idEntityPtr
	int         firstFreeIndex; // first free index in the entities array
	int         num_entities;   // current number <= MAX_GENTITIES
	idHashIndex entityHash;     // hash table to quickly find entities by name
	idWorldspawn        *world; // world entity
	idLinkList<idEntity> spawnedEntities; // all spawned entities

	// all thinking entities (idEntity::thinkFlags != 0)
	idLinkList<idEntity> activeEntities;

	// number of entities that became inactive in current frame
	int numEntitiesToDeactivate;

	// true if active lists needs to be reordered to place pushers at the front
	bool sortPushers;

	// true if active lists needs to be reordered to place physics team masters
	// before their slaves
	bool sortTeamMasters;

	// contains args that are kept around between levels
	idDict persistentLevelInfo;

	// can be used to automatically effect every material in the world that
	// references globalParms
	float globalShaderParms[MAX_GLOBAL_SHADER_PARMS];

	idRandom random; // random number generator used throughout the game

	idProgram program; // currently loaded script and data space
	idThread *frameCommandThread;

	idClip clip; // collision detection
	idPush push; // geometric pushing
	idPVS  pvs;  // potential visible set

	idTestModel *testmodel; // for development testing of models
	idEntityFx  *testFx;    // for development testing of fx

	// a target_sessionCommand can set this to return something to the session
	idStr sessionCommand;

	idMultiplayerGame mpGame; // handles rules for standard dm

	idSmokeParticles *smokeParticles; // global smoke trails
	idEditEntities   *editEntities;   // in game editing

	// don't allow skipping cinemetics until this time has passed so player
	// doesn't skip out accidently from a firefight
	int cinematicSkipTime;

	// cinematics have several camera changes, so keep track of when we stop
	// them so that we don't reset cinematicSkipTime unnecessarily
	int cinematicStopTime;

	// time to end cinematic when skipping.  there's a possibility of an
	// infinite loop if the map isn't set up right.
	int  cinematicMaxSkipTime;
	bool inCinematic; // game is playing cinematic (player controls frozen)
	bool skipCinematic;

	// are kept up to date with changes to serverInfo
	int framenum;
	int previousTime; // time in msec of last frame
	int time;         // in msec
#ifdef _D3XP
	// time since last update in milliseconds
	int msec;
#else
	// time since last update in milliseconds
	static const int msec = USERCMD_MSEC;
#endif

	int vacuumAreaNum; // -1 if level doesn't have any outside areas

	gameType_t gameType;
	bool       isMultiplayer; // set if the game is run in multiplayer mode
	bool isServer; // set if the game is run for a dedicated or listen server

	// set if the game is run for a client
	// discriminates between the RunFrame path and the ClientPrediction path
	// NOTE: on a listen server, isClient is false
	bool isClient;
	int  localClientNum; // number of the local client. MP: -1 on a dedicated
	idLinkList<idEntity> snapshotEntities; // entities from the last snapshot
	int                  realClientTime;   // real client time

	// true if this is a new game frame, not a rerun due to prediction
	bool  isNewFrame;
	float clientSmoothing; // smoothing of other clients in the view
	int   entityDefBits;   // bits required to store an entity def number

	// text names for surface types
	static const char *sufaceTypeNames[MAX_SURFACE_TYPES];

	// last entity with a GUI, used by Cmd_NextGUI_f
	idEntityPtr<idEntity> lastGUIEnt;

	int lastGUI; // last GUI on the lastGUIEnt

	// the world and the player have their own clocks in the expansion, for
	// slow motion. Without it there is just the one
	int SlowTime() const;
	int FastTime() const;

#ifdef _D3XP
	idEntityPtr<idEntity> portalSkyEnt;
	bool                  portalSkyActive;

	void SetPortalSkyEnt( idEntity *ent );
	bool IsPortalSkyAcive();

	timeState_t fast;
	timeState_t slow;

	slowmoState_t slowmoState;
	float         slowmoMsec;

	bool quickSlowmoReset;

	void ComputeSlowMsec();
	void RunTimeGroup2();

	void ResetSlowTimeVars();
	void QuickSlowmoReset();
#endif

	bool NeedRestart();

	void Tokenize( idStrList &out, const char *in );

	// ---------------------- Public idGame Interface -------------------

	idGameLocal();

	void Init() override;
	void Shutdown() override;
	void SetLocalClient( int clientNum ) override;
	void ThrottleUserInfo() override;
	const idDict *SetUserInfo( int clientNum, const idDict &userInfo,
		bool isClient, bool canModify ) override;
	const idDict *GetUserInfo( int clientNum ) override;
	void SetServerInfo( const idDict &serverInfo ) override;

	const idDict &GetPersistentPlayerInfo( int clientNum ) override;
	void SetPersistentPlayerInfo(
		int clientNum, const idDict &playerInfo ) override;
	void InitFromNewMap( const char *mapName, idRenderWorld *renderWorld,
		idSoundWorld *soundWorld, bool isServer, bool isClient,
		int randSeed ) override;
	bool InitFromSaveGame( const char *mapName, idRenderWorld *renderWorld,
		idSoundWorld *soundWorld, idFile *saveGameFile ) override;
	void SaveGame( idFile *saveGameFile ) override;
	void MapShutdown() override;
	void CacheDictionaryMedia( const idDict *dict ) override;
	void SpawnPlayer( int clientNum ) override;
	gameReturn_t RunFrame( const usercmd_t *clientCmds ) override;
	bool Draw( int clientNum ) override;
	escReply_t HandleESC( idUserInterface **gui ) override;
	idUserInterface *StartMenu() override;
	const char *HandleGuiCommands( const char *menuCommand ) override;
	void HandleMainMenuCommands(
		const char *menuCommand, idUserInterface *gui ) override;
	allowReply_t ServerAllowClient( int numClients, const char *IP,
		const char *guid, const char *password,
		char reason[MAX_STRING_CHARS] ) override;
	void ServerClientConnect( int clientNum, const char *guid ) override;
	void ServerClientBegin( int clientNum ) override;
	void ServerClientDisconnect( int clientNum ) override;
	void ServerWriteInitialReliableMessages( int clientNum ) override;
	void ServerWriteSnapshot( int clientNum, int sequence, idBitMsg &msg,
		byte *clientInPVS, int numPVSClients ) override;
	bool ServerApplySnapshot( int clientNum, int sequence ) override;
	void ServerProcessReliableMessage(
		int clientNum, const idBitMsg &msg ) override;
	void ClientReadSnapshot( int clientNum, int sequence, const int gameFrame,
		const int gameTime, const int dupeUsercmds, const int aheadOfServer,
		const idBitMsg &msg ) override;
	bool ClientApplySnapshot( int clientNum, int sequence ) override;
	void ClientProcessReliableMessage(
		int clientNum, const idBitMsg &msg ) override;
	gameReturn_t ClientPrediction( int clientNum, const usercmd_t *clientCmds,
		bool lastPredictFrame ) override;

	void GetClientStats( int clientNum, char *data, const int len ) override;
	void SwitchTeam( int clientNum, int team ) override;

	bool DownloadRequest( const char *IP, const char *guid, const char *paks,
		char urls[MAX_STRING_CHARS] ) override;

	void SelectTimeGroup( int timeGroup ) override;
	int GetTimeGroupTime( int timeGroup ) override;
	void GetBestGameType( const char *map, const char *gametype,
		char buf[MAX_STRING_CHARS] ) override;

	void GetMapLoadingGUI( char gui[MAX_STRING_CHARS] ) override;

	// ---------------------- Public idGameLocal Interface -------------------

	void Printf( const char *fmt, ... ) const
		id_attribute( ( format( printf, 2, 3 ) ) );
	void DPrintf( const char *fmt, ... ) const
		id_attribute( ( format( printf, 2, 3 ) ) );
	void Warning( const char *fmt, ... ) const
		id_attribute( ( format( printf, 2, 3 ) ) );
	void DWarning( const char *fmt, ... ) const
		id_attribute( ( format( printf, 2, 3 ) ) );
	void Error( const char *fmt, ... ) const
		id_attribute( ( format( printf, 2, 3 ) ) );

	// Initializes all map variables common to both save games and spawned games
	void LoadMap( const char *mapName, int randseed );

	void LocalMapRestart();
	void MapRestart();
	static void MapRestart_f( const idCmdArgs &args );

	// returns wether serverinfo settings have been modified
	bool NextMap();
	static void NextMap_f( const idCmdArgs &args );

	idMapFile *GetLevelMap();
	const char *GetMapName() const;

	int NumAAS() const;
	idAAS *GetAAS( int num ) const;
	idAAS *GetAAS( const char *name ) const;
	void SetAASAreaState(
		const idBounds &bounds, const int areaContents, bool closed );

	bool CheatsOk( bool requirePlayer = true );
	void SetSkill( int value );
	gameState_t GameState() const;
	idEntity *SpawnEntityType( const idTypeInfo &classdef,
		const idDict *args = nullptr, bool bIsClientReadSnapshot = false );
	bool SpawnEntityDef(
		const idDict &args, idEntity **ent = nullptr, bool setDefaults = true );
	int GetSpawnId( const idEntity *ent ) const;

	const idDeclEntityDef *FindEntityDef(
		const char *name, bool makeDefault = true ) const;
	const idDict *FindEntityDefDict(
		const char *name, bool makeDefault = true ) const;

	void RegisterEntity( idEntity *ent );
	void UnregisterEntity( idEntity *ent );

	bool RequirementMet(
		idEntity *activator, const idStr &requiredItem, int removeItem );

	void AlertAI( idEntity *ent );
	idActor *GetAlertEntity();

	bool InPlayerPVS( idEntity *ent ) const;
	bool InPlayerConnectedArea( idEntity *ent ) const;
#ifdef _D3XP
	pvsHandle_t GetPlayerPVS() { return playerPVS; };
#endif

	void SetCamera( idCamera *cam );
	idCamera *GetCamera() const;
	bool SkipCinematic();
	void CalcFov( float base_fov, float &fov_x, float &fov_y ) const;

	void AddEntityToHash( const char *name, idEntity *ent );
	bool RemoveEntityFromHash( const char *name, idEntity *ent );
	int GetTargets( const idDict &args, idList<idEntityPtr<idEntity>> &list,
		const char *ref ) const;

	// returns the master entity of a trace.  for example, if the trace entity
	// is the player's head, it will return the player.
	idEntity *GetTraceEntity( const trace_t &trace ) const;

	static void ArgCompletion_EntityName(
		const idCmdArgs &args, void ( *callback )( const char *s ) );
	idEntity *FindTraceEntity( idVec3 start, idVec3 end, const idTypeInfo &c,
		const idPlayer *skip ) const;
	idEntity *FindEntity( const char *name ) const;
	idEntity *FindEntityUsingDef( idEntity *from, const char *match ) const;
	int EntitiesWithinRadius( const idVec3 org, float radius,
		idEntity **entityList, int maxCount ) const;

	void KillBox( idEntity *ent, bool catch_teleport = false );
	void RadiusDamage( const idVec3 &origin, idEntity *inflictor,
		idEntity *attacker, idEntity *ignoreDamage, idEntity *ignorePush,
		const char *damageDefName, float dmgPower = 1.0f );
	void RadiusPush( const idVec3 &origin, const float radius, const float push,
		const idEntity *inflictor, const idEntity *ignore, float inflictorScale,
		const bool quake );
	void RadiusPushClipModel(
		const idVec3 &origin, const float push, const idClipModel *clipModel );

	void ProjectDecal( const idVec3 &origin, const idVec3 &dir, float depth,
		bool parallel, float size, const char *material, float angle = 0 );
	void BloodSplat( const idVec3 &origin, const idVec3 &dir, float size,
		const char *material );

	void CallFrameCommand( idEntity *ent, const function_t *frameCommand );
	void CallObjectFrameCommand( idEntity *ent, const char *frameCommand );

	const idVec3 &GetGravity() const;

	// added the following to assist licensees with merge issues
	int GetFrameNum() const { return framenum; };
	int GetTime() const { return time; };
	int GetMSec() const { return msec; };

	int GetNextClientNum( int current ) const;
	idPlayer *GetClientByNum( int current ) const;
	idPlayer *GetClientByName( const char *name ) const;
	idPlayer *GetClientByCmdArgs( const idCmdArgs &args ) const;

	idPlayer *GetLocalPlayer() const;

	void SpreadLocations();

	// May return NULL
	idLocationEntity *LocationForPoint( const idVec3 &point );
	idEntity *SelectInitialSpawnPoint( idPlayer *player );

	void SetPortalState( qhandle_t portal, int blockingBits );
	entityNetEvent_t *ReadEntityNetworkEvent( const idBitMsg &msg );
	void SaveEntityNetworkEvent(
		const idEntity *ent, int event, const idBitMsg *msg );
	void ServerSendChatMessage( int to, const char *name, const char *text );
	int ServerRemapDecl( int clientNum, declType_t type, int index );
	int ClientRemapDecl( declType_t type, int index );

	void SetGlobalMaterial( const idMaterial *mat );
	const idMaterial *GetGlobalMaterial();

	void SetGibTime( int _time ) { nextGibTime = _time; };
	int GetGibTime() { return nextGibTime; };

private:
	const static int INITIAL_SPAWN_COUNT = 1;

	idStr mapFileName; // name of the map, empty string if no map loaded

	// will be NULL during the game unless in-game editing is used
	idMapFile                 *mapFile;
	// the whole map for in-game editing, if mapFile is only a region of it
	std::unique_ptr<idMapFile> wholeMapFile;
	bool                       mapCycleLoaded;

	int spawnCount;
	int mapSpawnCount; // it's handy to know which entities are part of the map

	idLocationEntity **locationEntities; // for location names, etc

	idCamera         *camera;
	const idMaterial *globalMaterial; // for overriding everything

	idList<idAAS *> aasList; // area system
	idStrList       aasNames;

	idEntityPtr<idActor> lastAIAlertEntity;
	int                  lastAIAlertTime;

	// spawn args used during entity spawning  FIXME: shouldn't be necessary
	// anymore
	idDict spawnArgs;

	pvsHandle_t playerPVS;            // merged pvs of all players
	pvsHandle_t playerConnectedAreas; // all areas connected to any player area

	idVec3 gravity; // global gravity vector

	// keeps track of whether we're spawning, shutting down, or normal gameplay
	gameState_t gamestate;
	bool        influenceActive; // true when a phantasm is happening
	int         nextGibTime;

	idList<int> clientDeclRemap[MAX_CLIENTS][DECL_MAX_TYPES];

	entityState_t *clientEntityStates[MAX_CLIENTS][MAX_GENTITIES];
	int            clientPVS[MAX_CLIENTS][ENTITY_PVS_SIZE];
	snapshot_t    *clientSnapshots[MAX_CLIENTS];
	idBlockAlloc<entityState_t, 256> entityStateAllocator;
	idBlockAlloc<snapshot_t, 64>     snapshotAllocator;

	idEventQueue eventQueue;
	idEventQueue savedEventQueue;

	idStaticList<spawnSpot_t, MAX_GENTITIES> spawnSpots;
	idStaticList<idEntity *, MAX_GENTITIES>  initialSpots;
	int                                      currentInitialSpot;

#ifdef _D3XP
	idStaticList<spawnSpot_t, MAX_GENTITIES> teamSpawnSpots[2];
	idStaticList<idEntity *, MAX_GENTITIES>  teamInitialSpots[2];
	int                                      teamCurrentInitialSpot[2];
#endif

	idDict newInfo;

	idStrList shakeSounds;

	byte lagometer[LAGO_IMG_HEIGHT][LAGO_IMG_WIDTH][4];

	void Clear();
	void RemoveInactiveEntities();

	// returns true if the entity shouldn't be spawned at all in this game type
	// or difficulty level
	bool InhibitEntitySpawn( idDict &spawnArgs );
	// spawn entities from the map file
	void SpawnMapEntities();
	// commons used by init, shutdown, and restart
	void MapPopulate();
	void MapClear( bool clearClients );

	pvsHandle_t GetClientPVS( idPlayer *player, pvsType_t type );
	void SetupPlayerPVS();
	void FreePlayerPVS();
	void UpdateGravity();
	void SortActiveEntityList();
	void ShowTargets();
	void RunDebugInfo();
	void ShowEntityInfo( const idPlayer *player ) const;
	void ShowActiveEntities() const;
	void TestAAS( const idPlayer *player ) const;

	// steps of RunFrame
	int ThinkEntities();
	void FillGameReturn( gameReturn_t &ret, const idPlayer *player ) const;

	// steps of InitFromSaveGame
	void CacheMapMedia();
#ifdef _D3XP
	void RestoreSlowTime( idRestoreGame &savegame );
#endif

	// where a player of a multiplayer game appears
	idStaticList<spawnSpot_t, MAX_GENTITIES> &SpawnSpotsFor(
		const idPlayer *player );
	idEntity *FarSpawnSpot( const idPlayer       *player,
		idStaticList<spawnSpot_t, MAX_GENTITIES> &spots );

	void InitScriptForMap();

	void InitConsoleCommands();
	void ShutdownConsoleCommands();

	void InitAsyncNetwork();
	void ShutdownAsyncNetwork();
	void InitLocalClient( int clientNum );
	void InitClientDeclRemap( int clientNum );
	void ServerSendDeclRemapToClient(
		int clientNum, declType_t type, int index );
	void FreeSnapshotsOlderThanSequence( int clientNum, int sequence );
	bool ApplySnapshot( int clientNum, int sequence );
	void WriteGameStateToSnapshot( idBitMsgDelta &msg ) const;
	void ReadGameStateFromSnapshot( const idBitMsgDelta &msg );
	void NetworkEventWarning( const entityNetEvent_t *event, const char *fmt,
		... ) id_attribute( ( format( printf, 3, 4 ) ) );
	void ServerProcessEntityNetworkEventQueue();
	void ClientProcessEntityNetworkEventQueue();
	void ClientShowSnapshot( int clientNum ) const;
	// call after any change to serverInfo. Will update various quick-access
	// flags
	void UpdateServerInfoFlags();
	void RandomizeInitialSpawns();
	static int sortSpawnPoints( const void *ptr1, const void *ptr2 );

	void DumpOggSounds();
	void GetShakeSounds( const idDict *dict );
	void UpdateLagometer( int aheadOfServer, int dupeUsercmds );
};

//============================================================================

// The functions are next to the entities they are about
class idGameEditLocal : public idGameEdit {
public:
	void ParseSpawnArgsToRenderLight(
		const idDict *args, renderLight_t *renderLight ) override;
	void ParseSpawnArgsToRenderEntity(
		const idDict *args, renderEntity_t *renderEntity ) override;
	void ParseSpawnArgsToRefSound(
		const idDict *args, refSound_t *refSound ) override;

	idRenderModel *ANIM_GetModelFromEntityDef( const char *classname ) override;
	const idVec3 &ANIM_GetModelOffsetFromEntityDef(
		const char *classname ) override;
	idRenderModel *ANIM_GetModelFromEntityDef( const idDict *args ) override;
	idRenderModel *ANIM_GetModelFromName( const char *modelName ) override;
	const idMD5Anim *ANIM_GetAnimFromEntityDef(
		const char *classname, const char *animname ) override;
	int ANIM_GetNumAnimsFromEntityDef( const idDict *args ) override;
	const char *ANIM_GetAnimNameFromEntityDef(
		const idDict *args, int animNum ) override;
	const idMD5Anim *ANIM_GetAnim( const char *fileName ) override;
	int ANIM_GetLength( const idMD5Anim *anim ) override;
	int ANIM_GetNumFrames( const idMD5Anim *anim ) override;
	void ANIM_CreateAnimFrame( const idRenderModel *model,
		const idMD5Anim *anim, int numJoints, idJointMat *frame, int time,
		const idVec3 &offset, bool remove_origin_offset ) override;
	idRenderModel *ANIM_CreateMeshForAnim( idRenderModel *model,
		const char *classname, const char *animname, int frame,
		bool remove_origin_offset ) override;

	bool AF_SpawnEntity( const char *fileName ) override;
	void AF_UpdateEntities( const char *fileName ) override;
	void AF_UndoChanges() override;
	idRenderModel *AF_CreateMesh( const idDict &args, idVec3 &meshOrigin,
		idMat3 &meshAxis, bool &poseIsSet ) override;

	void ClearEntitySelection() override;
	int GetSelectedEntities( idEntity *list[], int max ) override;
	void AddSelectedEntity( idEntity *ent ) override;

	void TriggerSelected() override;

	const idDict *FindEntityDefDict(
		const char *name, bool makeDefault ) const override;
	void SpawnEntityDef( const idDict &args, idEntity **ent ) override;
	idEntity *FindEntity( const char *name ) const override;
	const char *GetUniqueEntityName( const char *classname ) const override;

	void EntityGetOrigin( idEntity *ent, idVec3 &org ) const override;
	void EntityGetAxis( idEntity *ent, idMat3 &axis ) const override;
	void EntitySetOrigin( idEntity *ent, const idVec3 &org ) override;
	void EntitySetAxis( idEntity *ent, const idMat3 &axis ) override;
	void EntityTranslate( idEntity *ent, const idVec3 &org ) override;
	const idDict *EntityGetSpawnArgs( idEntity *ent ) const override;
	void EntityUpdateChangeableSpawnArgs(
		idEntity *ent, const idDict *dict ) override;
	void EntityChangeSpawnArgs( idEntity *ent, const idDict *newArgs ) override;
	void EntityUpdateVisuals( idEntity *ent ) override;
	void EntitySetModel( idEntity *ent, const char *val ) override;
	void EntityStopSound( idEntity *ent ) override;
	void EntityDelete( idEntity *ent ) override;
	void EntitySetColor( idEntity *ent, const idVec3 color ) override;

	bool PlayerIsValid() const override;
	void PlayerGetOrigin( idVec3 &org ) const override;
	void PlayerGetAxis( idMat3 &axis ) const override;
	void PlayerGetViewAngles( idAngles &angles ) const override;
	void PlayerGetDeltaViewAngles( idAngles &angles ) const override;
	void PlayerGetEyePosition( idVec3 &org ) const override;

	const idDict *MapGetEntityDict( const char *name ) const override;
	void MapSave( const char *path ) const override;
	void MapSetEntityKeyVal(
		const char *name, const char *key, const char *val ) const override;
	void MapCopyDictToEntity(
		const char *name, const idDict *dict ) const override;
	int MapGetUniqueMatchingKeyVals(
		const char *key, const char *list[], const int max ) const override;
	void MapAddEntity( const idDict *dict ) const override;
	int MapGetEntitiesMatchingClassWithString( const char *classname,
		const char *match, const char *list[], const int max ) const override;
	void MapRemoveEntity( const char *name ) const override;
	void MapEntityTranslate( const char *name, const idVec3 &v ) const override;

	void HandleRequest(
		const char *operation, const char *parms, idStr &answer ) override;
};

//============================================================================

extern idGameLocal   gameLocal;
extern idAnimManager animationLib;

//============================================================================

// An error of the game. Nothing throws it: gameLocal.Error goes to
// common->Error, which throws the engine's idException.
class idGameError : public idException {
public:
	idGameError( const char *text ) : idException( text ) {}
};

//============================================================================

template<class type>
ID_INLINE idEntityPtr<type>::idEntityPtr() {
	spawnId = 0;
}

template<class type>
ID_INLINE void idEntityPtr<type>::Save( idSaveGame *savefile ) const {
	savefile->WriteInt( spawnId );
}

template<class type>
ID_INLINE void idEntityPtr<type>::Restore( idRestoreGame *savefile ) {
	savefile->ReadInt( spawnId );
}

template<class type>
ID_INLINE idEntityPtr<type> &idEntityPtr<type>::operator=( type *ent ) {
	if ( ent == nullptr ) {
		spawnId = 0;
	} else {
		spawnId = ( gameLocal.spawnIds[ent->entityNumber] << GENTITYNUM_BITS )
			| ent->entityNumber;
	}
	return *this;
}

template<class type>
ID_INLINE bool idEntityPtr<type>::IsValid() const {
	return ( gameLocal.spawnIds[spawnId & ( ( 1 << GENTITYNUM_BITS ) - 1 )]
		== ( spawnId >> GENTITYNUM_BITS ) );
}

template<class type>
ID_INLINE type *idEntityPtr<type>::GetEntity() const {
	int entityNum = spawnId & ( ( 1 << GENTITYNUM_BITS ) - 1 );
	if ( gameLocal.spawnIds[entityNum] == ( spawnId >> GENTITYNUM_BITS ) ) {
		return static_cast<type *>( gameLocal.entities[entityNum] );
	}
	return nullptr;
}

template<class type>
ID_INLINE int idEntityPtr<type>::GetEntityNum() const {
	return ( spawnId & ( ( 1 << GENTITYNUM_BITS ) - 1 ) );
}

ID_INLINE int idGameLocal::SlowTime() const {
#ifdef _D3XP
	return slow.time;
#else
	return time;
#endif
}

ID_INLINE int idGameLocal::FastTime() const {
#ifdef _D3XP
	return fast.time;
#else
	return time;
#endif
}

//============================================================================

//
// these defines work for all startsounds from all entity types
// make sure to change script/doom_defs.script if you add any channels, or
// change their order
//
enum gameSoundChannel_t {
	SND_CHANNEL_ANY = SCHANNEL_ANY,
	SND_CHANNEL_VOICE = SCHANNEL_ONE,
	SND_CHANNEL_VOICE2,
	SND_CHANNEL_BODY,
	SND_CHANNEL_BODY2,
	SND_CHANNEL_BODY3,
	SND_CHANNEL_WEAPON,
	SND_CHANNEL_ITEM,
	SND_CHANNEL_HEART,
	SND_CHANNEL_PDA,
	SND_CHANNEL_DEMONIC,
	SND_CHANNEL_RADIO,

	// internal use only.  not exposed to script or framecommands.
	SND_CHANNEL_AMBIENT,
	SND_CHANNEL_DAMAGE
};

// content masks
#define MASK_ALL   ( -1 )
#define MASK_SOLID ( CONTENTS_SOLID )
#define MASK_MONSTERSOLID \
	( CONTENTS_SOLID | CONTENTS_MONSTERCLIP | CONTENTS_BODY )
#define MASK_PLAYERSOLID \
	( CONTENTS_SOLID | CONTENTS_PLAYERCLIP | CONTENTS_BODY )
#define MASK_DEADSOLID        ( CONTENTS_SOLID | CONTENTS_PLAYERCLIP )
#define MASK_WATER            ( CONTENTS_WATER )
#define MASK_OPAQUE           ( CONTENTS_OPAQUE )
#define MASK_SHOT_RENDERMODEL ( CONTENTS_SOLID | CONTENTS_RENDERMODEL )
#define MASK_SHOT_BOUNDINGBOX ( CONTENTS_SOLID | CONTENTS_BODY )

const float DEFAULT_GRAVITY = 1066.0f;
#define DEFAULT_GRAVITY_STRING "1066"
const idVec3 DEFAULT_GRAVITY_VEC3( 0, 0, -DEFAULT_GRAVITY );

const int CINEMATIC_SKIP_DELAY = SEC2MS( 2.0f );

//============================================================================

#include "physics/Force.h"
#include "physics/Force_Constant.h"
#include "physics/Force_Drag.h"
#ifdef _D3XP
#include "physics/Force_Grab.h"
#endif
#include "physics/Force_Field.h"
#include "physics/Force_Spring.h"
#include "physics/Physics.h"
#include "physics/Physics_Static.h"
#include "physics/Physics_StaticMulti.h"
#include "physics/Physics_Base.h"
#include "physics/Physics_Actor.h"
#include "physics/Physics_Monster.h"
#include "physics/Physics_Player.h"
#include "physics/Physics_Parametric.h"
#include "physics/Physics_RigidBody.h"
#include "physics/Physics_AF.h"

#include "SmokeParticles.h"

#include "Entity.h"
#include "GameEdit.h"
#ifdef _D3XP
#include "Grabber.h"
#endif
#include "AF.h"
#include "IK.h"
#include "AFEntity.h"
#include "Misc.h"
#include "Actor.h"
#include "Projectile.h"
#include "Weapon.h"
#include "Light.h"
#include "WorldSpawn.h"
#include "Item.h"
#include "PlayerView.h"
#include "PlayerIcon.h"
#include "Player.h"
#include "Mover.h"
#include "Camera.h"
#include "Moveable.h"
#include "Target.h"
#include "Trigger.h"
#include "Sound.h"
#include "Fx.h"
#include "SecurityCamera.h"
#include "BrittleFracture.h"

#include "ai/AI.h"
#include "anim/Anim_Testmodel.h"

#include "script/Script_Compiler.h"
#include "script/Script_Interpreter.h"
#include "script/Script_Thread.h"
