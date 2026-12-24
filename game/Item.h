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

/*
==============================================================================

  Items the player can pick up or use.

==============================================================================
*/

// An item to pick up by walking over it. Its spawn args say what it gives, the
// player reads them. In multiplayer it comes back after a while.
class idItem : public idEntity {
public:
	CLASS_PROTOTYPE( idItem );

	idItem();
	~idItem() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void GetAttributes( idDict &attributes );
	virtual bool GiveToPlayer( idPlayer *player );
	virtual bool Pickup( idPlayer *player );
	void Think() override;
	void Present() override;

	enum {
		EVENT_PICKUP = idEntity::EVENT_MAXEVENTS,
		EVENT_RESPAWN,
		EVENT_RESPAWNFX,
#ifdef _D3XP
		EVENT_TAKEFLAG,
		EVENT_DROPFLAG,
		EVENT_FLAGRETURN,
		EVENT_FLAGCAPTURE,
#endif
		EVENT_MAXEVENTS
	};

	void ClientPredictionThink() override;
	bool ClientReceiveEvent(
		int event, int time, const idBitMsg &msg ) override;

	// networking
	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

private:
	idVec3 orgOrigin;
	bool   spin;
	bool   pulse;
	bool   canPickUp;

	// for item pulse effect
	int               itemShellHandle;
	const idMaterial *shellMaterial;

	// used to update the item pulse effect
	mutable bool inView;
	mutable int  inViewTime;
	mutable int  lastCycle;
	mutable int  lastRenderViewTime;

	bool UpdateRenderEntity(
		renderEntity_t *renderEntity, const renderView_t *renderView ) const;
	static bool ModelCallback(
		renderEntity_t *renderEntity, const renderView_t *renderView );

	void Event_DropToFloor();
	void Event_Touch( idEntity *other, trace_t *trace );
	void Event_Trigger( idEntity *activator );
	void Event_Respawn();
	void Event_RespawnFx();
};

// Gives a powerup for a number of seconds.
class idItemPowerup : public idItem {
public:
	CLASS_PROTOTYPE( idItemPowerup );

	idItemPowerup();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	bool GiveToPlayer( idPlayer *player ) override;

private:
	int time;
	int type;
};

// Tells the player about a new objective, with a picture that was taken by
// running the map with com_makingBuild. It is an item for its spawn args only,
// it is hidden and works by a trigger.
class idObjective : public idItem {
public:
	CLASS_PROTOTYPE( idObjective );

	idObjective();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

private:
	idVec3 playerPos;

	void Event_Trigger( idEntity *activator );
	void Event_HideObjective( idEntity *e );
	void Event_GetPlayerPos();
	void Event_CamShot();
};

// Puts a video into the player's PDA.
class idVideoCDItem : public idItem {
public:
	CLASS_PROTOTYPE( idVideoCDItem );

	void Spawn();
	bool GiveToPlayer( idPlayer *player ) override;
};

// A PDA, with the e-mails, logs and clearance of the person who had it.
class idPDAItem : public idItem {
public:
	CLASS_PROTOTYPE( idPDAItem );

	bool GiveToPlayer( idPlayer *player ) override;
};

// An item with rigid body physics. Things that monsters and players drop are
// made here. They are removed after five minutes, unless told otherwise.
class idMoveableItem : public idItem {
public:
	CLASS_PROTOTYPE( idMoveableItem );

	idMoveableItem();
	~idMoveableItem() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Think() override;
#ifdef _D3XP
	bool Collide( const trace_t &collision, const idVec3 &velocity ) override;
#endif
	bool Pickup( idPlayer *player ) override;

	static void DropItems(
		idAnimatedEntity *ent, const char *type, idList<idEntity *> *list );
	static idEntity *DropItem( const char *classname, const idVec3 &origin,
		const idMat3 &axis, const idVec3 &velocity, int activateDelay,
		int removeDelay );

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

#ifdef _D3XP
protected:
#else
private:
#endif
	idPhysics_RigidBody   physicsObj;
	idClipModel          *trigger;
	const idDeclParticle *smoke;
	int                   smokeTime;

#ifdef _D3XP
	int  nextSoundTime;
	bool repeatSmoke; // never stop updating the particles
#endif

	void Gib( const idVec3 &dir, const char *damageDefName );

	void Event_DropToFloor();
	void Event_Gib( const char *damageDefName );
};

#ifdef _D3XP

class idItemTeam : public idMoveableItem {
public:
	CLASS_PROTOTYPE( idItemTeam );

	idItemTeam();

	void Spawn();
	bool Pickup( idPlayer *player ) override;
	bool ClientReceiveEvent(
		int event, int time, const idBitMsg &msg ) override;
	void Think() override;

	void Drop( bool death = false ); // was the drop caused by death of carrier?
	void Return( idPlayer *player = nullptr );
	void Capture();

	void Present() override;

	// networking
	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

public:
	int  team;
	// TODO : turn this into a state :
	bool carried; // is it beeing carried by a player?
	bool dropped; // was it dropped?

private:
	idVec3 returnOrigin;
	idMat3 returnAxis;
	int    lastDrop;

	const idDeclSkin *skinDefault;
	const idDeclSkin *skinCarried;

	const function_t *scriptTaken;
	const function_t *scriptDropped;
	const function_t *scriptReturned;
	const function_t *scriptCaptured;

	int         lastNuggetDrop;
	const char *nuggetName;

	void Event_TakeFlag( idPlayer *player );
	void Event_DropFlag( bool death );
	void Event_FlagReturn( idPlayer *player = nullptr );
	void Event_FlagCapture();

	void PrivateReturn();
	function_t *LoadScript( const char *script );

	void SpawnNugget( idVec3 pos );
	void UpdateGuis();
};

#endif

// A PDA with physics.
class idMoveablePDAItem : public idMoveableItem {
public:
	CLASS_PROTOTYPE( idMoveablePDAItem );

	bool GiveToPlayer( idPlayer *player ) override;
};

/*
==============================================================================

  Item removers.

==============================================================================
*/

// Takes an item from the inventory of the player who triggers it.
class idItemRemover : public idEntity {
public:
	CLASS_PROTOTYPE( idItemRemover );

	void Spawn();
	void RemoveItem( idPlayer *player );

private:
	void Event_Trigger( idEntity *activator );
};

// Marks an objective as done. It does nothing before the idObjective with the
// same title was triggered.
class idObjectiveComplete : public idItemRemover {
public:
	CLASS_PROTOTYPE( idObjectiveComplete );

	idObjectiveComplete();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

private:
	idVec3 playerPos;

	void Event_Trigger( idEntity *activator );
	void Event_HideObjective( idEntity *e );
	void Event_GetPlayerPos();
};
