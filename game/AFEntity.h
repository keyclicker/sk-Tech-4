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

idMultiModelAF

Entity using multiple separate visual models animated with a single
articulated figure. Only used for debugging!

==============================================================================
*/
// only gib this often to keep performace hits when blowing up several mobs
const int GIB_DELAY = 200;

class idMultiModelAF : public idEntity {
public:
	CLASS_PROTOTYPE( idMultiModelAF );

	void Spawn();
	~idMultiModelAF() override;

	void Think() override;
	void Present() override;

protected:
	idPhysics_AF physicsObj;

	void SetModelForId( int id, const idStr &modelName );

private:
	idList<idRenderModel *> modelHandles;
	idList<int>             modelDefHandles;
};

/*
==============================================================================

idChain

Chain hanging down from the ceiling. Only used for debugging!

==============================================================================
*/

class idChain : public idMultiModelAF {
public:
	CLASS_PROTOTYPE( idChain );

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

protected:
	void InitChain();
	void BuildChain( const idStr &name, const idVec3 &origin, float linkLength,
		float linkWidth, float density, int numLinks, bool bindToWorld = true );
};

/*
==============================================================================

idAFAttachment

A head that is bound to a joint of a character. It has a model and animations of
its own, but damage and impacts go to the body.

==============================================================================
*/

class idAFAttachment : public idAnimatedEntity {
public:
	CLASS_PROTOTYPE( idAFAttachment );

	idAFAttachment();
	~idAFAttachment() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void SetBody(
		idEntity *bodyEnt, const char *headModel, jointHandle_t attachJoint );
	void ClearBody();
	idEntity *GetBody() const;

	void Think() override;

	void Hide() override;
	void Show() override;

	void PlayIdleAnim( int blendTime );

	void GetImpactInfo( idEntity *ent, int id, const idVec3 &point,
		impactInfo_t *info ) override;
	void ApplyImpulse( idEntity *ent, int id, const idVec3 &point,
		const idVec3 &impulse ) override;
	void AddForce( idEntity *ent, int id, const idVec3 &point,
		const idVec3 &force ) override;

	void Damage( idEntity *inflictor, idEntity *attacker, const idVec3 &dir,
		const char *damageDefName, const float damageScale,
		const int location ) override;
	void AddDamageEffect( const trace_t &collision, const idVec3 &velocity,
		const char *damageDefName ) override;

	void SetCombatModel();
	idClipModel *GetCombatModel() const;
	virtual void LinkCombat();
	virtual void UnlinkCombat();

protected:
	idEntity     *body;
	idClipModel  *combatModel; // render model for hit detection of head
	int           idleAnim;
	jointHandle_t attachJoint;
};

/*
==============================================================================

idAFEntity_Base

The base of entities with an articulated figure. The model is animated until the
figure is started, from then on the physics moves it. Bullets hit the combat
model, which is the animated model itself.

==============================================================================
*/

class idAFEntity_Base : public idAnimatedEntity {
public:
	CLASS_PROTOTYPE( idAFEntity_Base );

	idAFEntity_Base();
	~idAFEntity_Base() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;
	void GetImpactInfo( idEntity *ent, int id, const idVec3 &point,
		impactInfo_t *info ) override;
	void ApplyImpulse( idEntity *ent, int id, const idVec3 &point,
		const idVec3 &impulse ) override;
	void AddForce( idEntity *ent, int id, const idVec3 &point,
		const idVec3 &force ) override;
	bool Collide( const trace_t &collision, const idVec3 &velocity ) override;
	bool GetPhysicsToVisualTransform( idVec3 &origin, idMat3 &axis ) override;
	bool UpdateAnimationControllers() override;
	void FreeModelDef() override;

	virtual bool LoadAF();
	bool IsActiveAF() const { return af.IsActive(); }
	const char *GetAFName() const { return af.GetName(); }
	idPhysics_AF *GetAFPhysics() { return af.GetPhysics(); }

	void SetCombatModel();
	idClipModel *GetCombatModel() const;
	// contents of combatModel can be set to 0 or re-enabled (mp)
	void SetCombatContents( bool enable );
	virtual void LinkCombat();
	virtual void UnlinkCombat();

	int BodyForClipModelId( int id ) const;

	void SaveState( idDict &args ) const;
	void LoadState( const idDict &args );

	void AddBindConstraints();
	void RemoveBindConstraints();

	void ShowEditingDialog() override;

	static void DropAFs(
		idEntity *ent, const char *type, idList<idEntity *> *list );

protected:
	idAF         af;          // articulated figure
	idClipModel *combatModel; // render model for hit detection
	int          combatModelContents;
	idVec3       spawnOrigin;   // spawn origin
	idMat3       spawnAxis;     // rotation axis used when spawned
	int          nextSoundTime; // next time this can make a sound

	void Event_SetConstraintPosition( const char *name, const idVec3 &pos );
};

/*
==============================================================================

idAFEntity_Gibbable

==============================================================================
*/

extern const idEventDef EV_Gib;
extern const idEventDef EV_Gibbed;

// Can be blown to pieces: enough damage swaps the model for a skeleton and
// throws gibs around. "health" goes below zero before that happens.
class idAFEntity_Gibbable : public idAFEntity_Base {
public:
	CLASS_PROTOTYPE( idAFEntity_Gibbable );

	idAFEntity_Gibbable();
	~idAFEntity_Gibbable() override;

	void Spawn();
	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );
	void Present() override;
	void Damage( idEntity *inflictor, idEntity *attacker, const idVec3 &dir,
		const char *damageDefName, const float damageScale,
		const int location ) override;
#ifdef _D3XP
	void SetThrown( bool isThrown );
	bool Collide( const trace_t &collision, const idVec3 &velocity ) override;
#endif
	virtual void SpawnGibs( const idVec3 &dir, const char *damageDefName );

#ifdef _D3XP
	bool IsGibbed() { return gibbed; };
#endif

protected:
	idRenderModel *skeletonModel;
	int            skeletonModelDefHandle;
	bool           gibbed;

#ifdef _D3XP
	bool wasThrown;
#endif

	virtual void Gib( const idVec3 &dir, const char *damageDefName );
	void InitSkeletonModel();

	void Event_Gib( const char *damageDefName );
};

/*
==============================================================================

    idAFEntity_Generic

    A ragdoll without a mind, like a corpse in a map. It rests until it is hit
    or, with "nodrop", triggered.

==============================================================================
*/

class idAFEntity_Generic : public idAFEntity_Gibbable {
public:
	CLASS_PROTOTYPE( idAFEntity_Generic );

	idAFEntity_Generic();
	~idAFEntity_Generic() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;
	void KeepRunningPhysics() { keepRunningPhysics = true; }

private:
	void Event_Activate( idEntity *activator );

	bool keepRunningPhysics;
};

/*
==============================================================================

idAFEntity_WithAttachedHead

The same for a body whose head is another model. The entity spawns the head and
removes it again.

==============================================================================
*/

class idAFEntity_WithAttachedHead : public idAFEntity_Gibbable {
public:
	CLASS_PROTOTYPE( idAFEntity_WithAttachedHead );

	idAFEntity_WithAttachedHead();
	~idAFEntity_WithAttachedHead() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void SetupHead();

	void Think() override;

	void Hide() override;
	void Show() override;
	void ProjectOverlay( const idVec3 &origin, const idVec3 &dir, float size,
		const char *material ) override;

	void LinkCombat() override;
	void UnlinkCombat() override;

protected:
	void Gib( const idVec3 &dir, const char *damageDefName ) override;

#ifndef _D3XP
private:
#else
public:
#endif
	idEntityPtr<idAFAttachment> head;

	void Event_Gib( const char *damageDefName );
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idAFEntity_Vehicle

The base of vehicles that a player drives. The driver is bound to the vehicle
while it is in use, and Use also is how to get out.

==============================================================================
*/

class idAFEntity_Vehicle : public idAFEntity_Base {
public:
	CLASS_PROTOTYPE( idAFEntity_Vehicle );

	idAFEntity_Vehicle();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Use( idPlayer *player );

protected:
	idPlayer             *player;
	jointHandle_t         eyesJoint;
	jointHandle_t         steeringWheelJoint;
	float                 wheelRadius;
	float                 steerAngle;
	float                 steerSpeed;
	const idDeclParticle *dustSmoke;

	float GetSteerAngle();
};

/*
==============================================================================

idAFEntity_VehicleSimple

A car whose wheels are not bodies: four suspensions trace to the ground and push
the chassis. The wheels are only drawn there.

==============================================================================
*/

class idAFEntity_VehicleSimple : public idAFEntity_Vehicle {
public:
	CLASS_PROTOTYPE( idAFEntity_VehicleSimple );

	idAFEntity_VehicleSimple();
	~idAFEntity_VehicleSimple() override;

	void Spawn();
	void Think() override;

protected:
	idClipModel               *wheelModel;
	idAFConstraint_Suspension *suspension[4];
	jointHandle_t              wheelJoints[4];
	float                      wheelAngles[4];
};

/*
==============================================================================

idAFEntity_VehicleFourWheels

A car whose four wheels are bodies of the articulated figure, turned by motors
in their contacts with the ground.

==============================================================================
*/

class idAFEntity_VehicleFourWheels : public idAFEntity_Vehicle {
public:
	CLASS_PROTOTYPE( idAFEntity_VehicleFourWheels );

	idAFEntity_VehicleFourWheels();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Think() override;

protected:
	void FindWheels();

	idAFBody             *wheels[4];
	idAFConstraint_Hinge *steering[2];
	jointHandle_t         wheelJoints[4];
	float                 wheelAngles[4];
};

/*
==============================================================================

idAFEntity_VehicleSixWheels

The same with six wheels, all of them driven. Without a player in it, the
derived class sets force, velocity and steerAngle.

==============================================================================
*/

class idAFEntity_VehicleSixWheels : public idAFEntity_Vehicle {
public:
	CLASS_PROTOTYPE( idAFEntity_VehicleSixWheels );

	idAFEntity_VehicleSixWheels();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void Think() override;

#ifdef _D3XP
	float force;
	float velocity;
	float steerAngle;
#endif

private:
	void FindWheels();

	idAFBody             *wheels[6];
	idAFConstraint_Hinge *steering[4];
	jointHandle_t         wheelJoints[6];
	float                 wheelAngles[6];
};

#ifdef _D3XP
/*
==============================================================================

idAFEntity_VehicleAutomated

A six wheeled vehicle that drives along waypoints without a driver.

==============================================================================
*/

class idAFEntity_VehicleAutomated : public idAFEntity_VehicleSixWheels {
public:
	CLASS_PROTOTYPE( idAFEntity_VehicleAutomated );

	idAFEntity_VehicleAutomated();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void PostSpawn();
	void Think() override;

private:
	idEntityPtr<idEntity> waypoint;
	float                 steeringSpeed;
	float                 currentSteering;
	float                 idealSteering;
	float                 originHeight;

	void Event_SetVelocity( float _velocity );
	void Event_SetTorque( float _torque );
	void Event_SetSteeringSpeed( float _steeringSpeed );
	void Event_SetWayPoint( idEntity *_waypoint );
};
#endif

/*
==============================================================================

idAFEntity_SteamPipe

A broken pipe that hangs from the wall, and is thrown around by the steam that
it lets out.

==============================================================================
*/

class idAFEntity_SteamPipe : public idAFEntity_Base {
public:
	CLASS_PROTOTYPE( idAFEntity_SteamPipe );

	idAFEntity_SteamPipe();
	~idAFEntity_SteamPipe() override;

	void Spawn();
	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	int              steamBody;
	float            steamForce;
	float            steamUpForce;
	idForce_Constant force;
	renderEntity_t   steamRenderEntity;
	qhandle_t        steamModelDefHandle;

	void InitSteamRenderEntity();
};

/*
==============================================================================

idAFEntity_ClawFourFingers

A crane's claw. Scripts open and close its fingers.

==============================================================================
*/

class idAFEntity_ClawFourFingers : public idAFEntity_Base {
public:
	CLASS_PROTOTYPE( idAFEntity_ClawFourFingers );

	idAFEntity_ClawFourFingers();

	void Spawn();
	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	idAFConstraint_Hinge *fingers[4];

	void Event_SetFingerAngle( float angle );
	void Event_StopFingers();
};

#ifdef _D3XP

/**
 * idHarvestable contains all of the code required to turn an entity into a
 * harvestable entity. The entity must create an instance of this class and call
 * the appropriate interface methods at the correct time.
 */
class idHarvestable : public idEntity {
public:
	CLASS_PROTOTYPE( idHarvestable );

	idHarvestable();
	~idHarvestable() override;

	void Spawn();
	void Init( idEntity *parent );
	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void SetParent( idEntity *parent );

	void Think() override;
	void Gib();

protected:
	idEntityPtr<idEntity> parentEnt;
	float                 triggersize;
	idClipModel          *trigger;
	float                 giveDelay;
	float                 removeDelay;
	bool                  given;

	idEntityPtr<idPlayer> player;
	int                   startTime;

	bool                    fxFollowPlayer;
	idEntityPtr<idEntityFx> fx;
	idStr                   fxOrient;

	void BeginBurn();
	void BeginFX();
	void CalcTriggerBounds( float size, idBounds &bounds );

	bool GetFxOrientationAxis( idMat3 &mat );

	void Event_SpawnHarvestTrigger();
	void Event_Touch( idEntity *other, trace_t *trace );
};

/*
==============================================================================

idAFEntity_Harvest

A corpse that something can be harvested from. The idHarvestable that it spawns
does the work, and removes the corpse afterwards.

==============================================================================
*/

class idAFEntity_Harvest : public idAFEntity_WithAttachedHead {
public:
	CLASS_PROTOTYPE( idAFEntity_Harvest );

	idAFEntity_Harvest();
	~idAFEntity_Harvest() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

	void Gib( const idVec3 &dir, const char *damageDefName ) override;

protected:
	idEntityPtr<idHarvestable> harvestEnt;

	void Event_SpawnHarvestEntity();
};
#endif
