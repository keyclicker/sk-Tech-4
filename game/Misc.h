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

idSpawnableEntity

A simple, spawnable entity with a model and no functionable ability of it's own.
For example, it can be used as a placeholder during development, for marking
locations on maps for script, or for simple placed models without any behavior
that can be bound to other entities.  Should not be subclassed.
==============================================================================
*/

class idSpawnableEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idSpawnableEntity );

	void Spawn();

private:
};

/*
==============================================================================

  Potential spawning position for players.
  The first time a player enters the game, they will be at an 'initial' spot.
  Targets will be fired when someone spawns in on them.

  When triggered, will cause player to be teleported to spawn spot.

==============================================================================
*/

class idPlayerStart : public idEntity {
public:
	CLASS_PROTOTYPE( idPlayerStart );

	enum {
		EVENT_TELEPORTPLAYER = idEntity::EVENT_MAXEVENTS,
		EVENT_MAXEVENTS
	};

	idPlayerStart();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	bool ClientReceiveEvent(
		int event, int time, const idBitMsg &msg ) override;

private:
	int teleportStage;

	void Event_TeleportPlayer( idEntity *activator );
	void Event_TeleportStage( idEntity *player );
	void TeleportPlayer( idPlayer *player );
};

/*
==============================================================================

  Non-displayed entity used to activate triggers when it touches them.
  Bind to a mover to have the mover activate a trigger as it moves.
  When target by triggers, activating the trigger will toggle the
  activator on and off. Check "start_off" to have it spawn disabled.

==============================================================================
*/

class idActivator : public idEntity {
public:
	CLASS_PROTOTYPE( idActivator );

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	bool stay_on;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

  Path entities for monsters to follow.

==============================================================================
*/
class idPathCorner : public idEntity {
public:
	CLASS_PROTOTYPE( idPathCorner );

	void Spawn();

	static void DrawDebugInfo();

	static idPathCorner *RandomPath(
		const idEntity *source, const idEntity *ignore );

private:
	void Event_RandomPath();
};

/*
==============================================================================

  Object that fires targets and changes shader parms when damaged.

==============================================================================
*/

class idDamagable : public idEntity {
public:
	CLASS_PROTOTYPE( idDamagable );

	idDamagable();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Killed( idEntity *inflictor, idEntity *attacker, int damage,
		const idVec3 &dir, int location ) override;

#ifdef _D3XP
	void Hide() override;
	void Show() override;
#endif

private:
	int count;
	int nextTriggerTime;

	void BecomeBroken( idEntity *activator );
	void Event_BecomeBroken( idEntity *activator );
	void Event_RestoreDamagable();
};

/*
==============================================================================

  Hidden object that explodes when activated

==============================================================================
*/

class idExplodable : public idEntity {
public:
	CLASS_PROTOTYPE( idExplodable );

	void Spawn();

private:
	void Event_Explode( idEntity *activator );
};

/*
==============================================================================

  idSpring

  Pulls two entities together with a spring, "ent1" and "ent2". One that is not
  named is the world. Neither is the spring itself, it has no body.

==============================================================================
*/

class idSpring : public idEntity {
public:
	CLASS_PROTOTYPE( idSpring );

	idSpring();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

	void Think() override;

private:
	idEntityPtr<idEntity> ent1;
	idEntityPtr<idEntity> ent2;
	int                   id1;
	int                   id2;
	idVec3                p1;
	idVec3                p2;
	idForce_Spring        spring;

	void InitSpring();
	void Event_LinkSpring();
};

/*
==============================================================================

  idForceField

  Pushes what is inside its brush: along a direction, away from the center or
  towards it. If it has a target, it pushes towards that. Triggers turn it on
  and off.

==============================================================================
*/

class idForceField : public idEntity {
public:
	CLASS_PROTOTYPE( idForceField );

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

	void Think() override;

private:
	idForce_Field forceField;

	void Toggle();

	void Event_Activate( idEntity *activator );
	void Event_Toggle();
	void Event_FindTargets();
};

/*
==============================================================================

  idAnimated

  A model that plays the animations of its spawn args when it is triggered, for
  scripted scenes. It can turn into a ragdoll and launch missiles, but has no
  AI: a character that thinks is an idAI.

==============================================================================
*/

class idAnimated : public idAFEntity_Gibbable {
public:
	CLASS_PROTOTYPE( idAnimated );

	idAnimated();
	~idAnimated() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	bool LoadAF() override;
	bool StartRagdoll();
	bool GetPhysicsToSoundTransform( idVec3 &origin, idMat3 &axis ) override;

private:
	int                   num_anims;
	int                   current_anim_index;
	int                   anim;
	int                   blendFrames;
	jointHandle_t         soundJoint;
	idEntityPtr<idEntity> activator;
	bool                  activated;

	void PlayNextAnim();

	void Event_Activate( idEntity *activator );
	void Event_Start();
	void Event_StartRagdoll();
	void Event_AnimDone( int animIndex );
	void Event_Footstep();
	void Event_LaunchMissiles( const char *projectilename, const char *sound,
		const char *launchjoint, const char *targetjoint, int numshots,
		int framedelay );
	void Event_LaunchMissilesUpdate(
		int launchjoint, int targetjoint, int numshots, int framedelay );
#ifdef _D3XP
	void Event_SetAnimation( const char *animName );
	void Event_GetAnimationLength();
#endif
};

/*
==============================================================================

  idStaticEntity

  A model that stays where it is, or moves with what it is bound to. Triggers
  switch it on and off, it can fade its color.

  With "inline" it is a part of the world's geometry already, and the entity
  hides and does nothing.

==============================================================================
*/

class idStaticEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idStaticEntity );

	idStaticEntity();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void ShowEditingDialog() override;
	void Hide() override;
	void Show() override;
	void Fade( const idVec4 &to, float fadeTime );
	void Think() override;

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

private:
	void Event_Activate( idEntity *activator );

	int    spawnTime;
	bool   active;
	idVec4 fadeFrom;
	idVec4 fadeTo;
	int    fadeStart;
	int    fadeEnd;
	bool   runGui;
};

/*
==============================================================================

idFuncEmitter

A particle system that triggers start and stop. The particles that are out
finish their life after a stop, "hidden" only means that no more come.

==============================================================================
*/

class idFuncEmitter : public idStaticEntity {
public:
	CLASS_PROTOTYPE( idFuncEmitter );

	idFuncEmitter();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Event_Activate( idEntity *activator );

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

private:
	bool hidden;
};

/*
==============================================================================

idFuncSmoke

Emits smoke into gameLocal.smokeParticles until it is triggered again. Unlike an
idFuncEmitter, particles stay where they came out when it moves.

==============================================================================
*/

class idFuncSmoke : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncSmoke );

	idFuncSmoke();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;
	void Event_Activate( idEntity *activator );

private:
	int                   smokeTime;
	const idDeclParticle *smoke;
	bool                  restart;
};

/*
==============================================================================

idFuncSplat

An emitter that also splatters decals on what is in front of it, shortly after
each trigger.

==============================================================================
*/

class idFuncSplat : public idFuncEmitter {
public:
	CLASS_PROTOTYPE( idFuncSplat );

	idFuncSplat();

	void Spawn();

private:
	void Event_Activate( idEntity *activator );
	void Event_Splat();
};

/*
==============================================================================

idTextEntity

Draws its text into the level, for notes of the level designers. Visible in
developer mode only, unless "force" is set.

==============================================================================
*/

class idTextEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idTextEntity );

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	idStr text;
	bool  playerOriented;
};

/*
==============================================================================

idLocationEntity

Names the area it is in, for the HUD and the scoreboard. The name holds for all
areas that can be reached from there without passing an
idLocationSeparatorEntity or an idVacuumSeparatorEntity.

==============================================================================
*/

class idLocationEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idLocationEntity );

	void Spawn();

	const char *GetLocation() const;

private:
};

// Ends a location at the portal it touches.
class idLocationSeparatorEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idLocationSeparatorEntity );

	void Spawn();

private:
};

// Keeps air in: the portal it touches blocks the vacuum and separates
// locations. Triggering it opens the leak, nothing closes it again.
class idVacuumSeparatorEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idVacuumSeparatorEntity );

	idVacuumSeparatorEntity();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Event_Activate( idEntity *activator );

private:
	qhandle_t portal;
};

// Marks the outside: everything that is connected to its area has no air. There
// can be only one in a level.
class idVacuumEntity : public idEntity {
public:
	CLASS_PROTOTYPE( idVacuumEntity );

	void Spawn();

private:
};

/*
==============================================================================

  idBeam

  One end of a beam. It draws the beam from itself to the first idBeam that it
  targets, and follows it when that end moves.

==============================================================================
*/

class idBeam : public idEntity {
public:
	CLASS_PROTOTYPE( idBeam );

	idBeam();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

	void SetMaster( idBeam *masterbeam );
	void SetBeamTarget( const idVec3 &origin );

	void Show() override;

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

private:
	void Event_MatchTarget();
	void Event_Activate( idEntity *activator );

	idEntityPtr<idBeam> target;
	idEntityPtr<idBeam> master;
};

/*
==============================================================================

  idLiquid

==============================================================================
*/

class idRenderModelLiquid;

// A liquid surface. Its waves are the work of its model, an
// idRenderModelLiquid, the entity adds nothing: touching it has no effect.
class idLiquid : public idEntity {
public:
	CLASS_PROTOTYPE( idLiquid );

	void Spawn();

private:
	void Event_Touch( idEntity *other, trace_t *trace );
};

/*
==============================================================================

  idShaking

  Shakes its model a little around the place where it stands. Triggers switch it
  on and off.

==============================================================================
*/

class idShaking : public idEntity {
public:
	CLASS_PROTOTYPE( idShaking );

	idShaking();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	idPhysics_Parametric physicsObj;
	bool                 active;

	void BeginShaking();
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

  idEarthQuake

  Shakes the view of the players and the things that lie around, with a sound,
  now and then or when it is triggered.

==============================================================================
*/

class idEarthQuake : public idEntity {
public:
	CLASS_PROTOTYPE( idEarthQuake );

	idEarthQuake();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	int   nextTriggerTime;
	int   shakeStopTime;
	float wait;
	float random;
	bool  triggered;
	bool  playerOriented;
	bool  disabled;
	float shakeTime;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

  idFuncPortal

  Closes the portal it touches: sight, sound, air and all. Triggers open and
  close it. Doors do that by themselves.

==============================================================================
*/

class idFuncPortal : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncPortal );

	idFuncPortal();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	qhandle_t portal;
	bool      state;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

  idFuncAASPortal

  Closes the way for monsters through its bounds, and opens it again, each time
  it is triggered. It only does that for cluster portals of the AAS.

==============================================================================
*/

class idFuncAASPortal : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncAASPortal );

	idFuncAASPortal();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	bool state;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

  idFuncAASObstacle

  Marks its bounds as blocked for the routing of monsters, and as free again,
  each time it is triggered. Nothing is there to collide with.

==============================================================================
*/

class idFuncAASObstacle : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncAASObstacle );

	idFuncAASObstacle();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	bool state;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idFuncRadioChatter

Plays a message on the player's radio, and shows on the HUD that somebody is
talking.

==============================================================================
*/

class idFuncRadioChatter : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncRadioChatter );

	idFuncRadioChatter();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	float time;
	void Event_Activate( idEntity *activator );
	void Event_ResetRadioHud( idEntity *activator );
};

/*
==============================================================================

  idPhantomObjects

  Lifts the objects it targets and throws them at whoever triggered it, one
  after another. It stops when it is triggered again.

==============================================================================
*/

class idPhantomObjects : public idEntity {
public:
	CLASS_PROTOTYPE( idPhantomObjects );

	idPhantomObjects();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	void Event_Activate( idEntity *activator );
	void Event_Throw();
	void Event_ShakeObject( idEntity *object, int starttime );

	int                  end_time;
	float                throw_time;
	float                shake_time;
	idVec3               shake_ang;
	float                speed;
	int                  min_wait;
	int                  max_wait;
	idEntityPtr<idActor> target;
	idList<int>          targetTime;
	idList<idVec3>       lastTargetPos;
};

#ifdef _D3XP
/*
==============================================================================

idShockwave

A wave that grows from "startsize" to "endsize" when it is triggered, and hits
things as its front passes them. The player is hurt once at most.

==============================================================================
*/
class idShockwave : public idEntity {
public:
	CLASS_PROTOTYPE( idShockwave );

	idShockwave();
	~idShockwave() override;

	void Spawn();
	void Think() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	void Event_Activate( idEntity *activator );

	bool isActive;
	int  startTime;
	int  duration;

	float startSize;
	float endSize;
	float currentSize;

	float magnitude;

	float height;
	bool  playerDamaged;
	float playerDamageSize;
};

/*
==============================================================================

idFuncMountedObject

Something the player mounts by touching it. The player is bound to it and can
only look around within an arc.

==============================================================================
*/
class idFuncMountedObject : public idEntity {
public:
	CLASS_PROTOTYPE( idFuncMountedObject );

	idFuncMountedObject();
	~idFuncMountedObject() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Think() override;

	void GetAngleRestrictions( int &yaw_min, int &yaw_max, int &pitch );

private:
	int harc;
	int varc;

	void Event_Touch( idEntity *other, trace_t *trace );
	void Event_Activate( idEntity *activator );

public:
	bool        isMounted;
	function_t *scriptFunction;
	idPlayer   *mountedPlayer;
};

// A mounted gun: it aims the turret it targets where the player looks, and
// fires while the attack button is down.
class idFuncMountedWeapon : public idFuncMountedObject {
public:
	CLASS_PROTOTYPE( idFuncMountedWeapon );

	idFuncMountedWeapon();
	~idFuncMountedWeapon() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Think() override;

private:
	// The actual turret that moves with the player's view
	idEntityPtr<idEntity> turret;

	// the muzzle bone's position, used for launching projectiles and trailing
	// smoke
	idVec3 muzzleOrigin;
	idMat3 muzzleAxis;

	float weaponLastFireTime;
	float weaponFireDelay;

	const idDict *projectile;

	const idSoundShader *soundFireWeapon;

	void Event_PostSpawn();
};

/*
==============================================================================

idPortalSky

The point of view for a sky that is drawn from another place of the map. The
last one that is spawned or triggered counts.

==============================================================================
*/
class idPortalSky : public idEntity {
public:
	CLASS_PROTOTYPE( idPortalSky );

	idPortalSky();
	~idPortalSky() override;

	void Spawn();
	void Event_PostSpawn();
	void Event_Activate( idEntity *activator );
};

#endif /* _D3XP */
