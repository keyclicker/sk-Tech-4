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

    Physics base for a moving object using one or more collision models.

==============================================================================
*/

#define contactEntity_t idEntityPtr<idEntity>

class idPhysics_Base : public idPhysics {
public:
	CLASS_PROTOTYPE( idPhysics_Base );

	idPhysics_Base();
	~idPhysics_Base() override;

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

public: // common physics interface
	void SetSelf( idEntity *e ) override;

	void SetClipModel( idClipModel *model, float density, int id = 0,
		bool freeOld = true ) override;
	idClipModel *GetClipModel( int id = 0 ) const override;
	int GetNumClipModels() const override;

	void SetMass( float mass, int id = -1 ) override;
	float GetMass( int id = -1 ) const override;

	void SetContents( int contents, int id = -1 ) override;
	int GetContents( int id = -1 ) const override;

	void SetClipMask( int mask, int id = -1 ) override;
	int GetClipMask( int id = -1 ) const override;

	const idBounds &GetBounds( int id = -1 ) const override;
	const idBounds &GetAbsBounds( int id = -1 ) const override;

	bool Evaluate( int timeStepMSec, int endTimeMSec ) override;
	void UpdateTime( int endTimeMSec ) override;
	int GetTime() const override;

	void GetImpactInfo(
		const int id, const idVec3 &point, impactInfo_t *info ) const override;
	void ApplyImpulse(
		const int id, const idVec3 &point, const idVec3 &impulse ) override;
	void AddForce(
		const int id, const idVec3 &point, const idVec3 &force ) override;
	void Activate() override;
	void PutToRest() override;
	bool IsAtRest() const override;
	int GetRestStartTime() const override;
	bool IsPushable() const override;

	void SaveState() override;
	void RestoreState() override;

	void SetOrigin( const idVec3 &newOrigin, int id = -1 ) override;
	void SetAxis( const idMat3 &newAxis, int id = -1 ) override;

	void Translate( const idVec3 &translation, int id = -1 ) override;
	void Rotate( const idRotation &rotation, int id = -1 ) override;

	const idVec3 &GetOrigin( int id = 0 ) const override;
	const idMat3 &GetAxis( int id = 0 ) const override;

	void SetLinearVelocity(
		const idVec3 &newLinearVelocity, int id = 0 ) override;
	void SetAngularVelocity(
		const idVec3 &newAngularVelocity, int id = 0 ) override;

	const idVec3 &GetLinearVelocity( int id = 0 ) const override;
	const idVec3 &GetAngularVelocity( int id = 0 ) const override;

	void SetGravity( const idVec3 &newGravity ) override;
	const idVec3 &GetGravity() const override;
	const idVec3 &GetGravityNormal() const override;

	void ClipTranslation( trace_t &results, const idVec3 &translation,
		const idClipModel *model ) const override;
	void ClipRotation( trace_t &results, const idRotation &rotation,
		const idClipModel *model ) const override;
	int ClipContents( const idClipModel *model ) const override;

	void DisableClip() override;
	void EnableClip() override;

	void UnlinkClip() override;
	void LinkClip() override;

	bool EvaluateContacts() override;
	int GetNumContacts() const override;
	const contactInfo_t &GetContact( int num ) const override;
	void ClearContacts() override;
	void AddContactEntity( idEntity *e ) override;
	void RemoveContactEntity( idEntity *e ) override;

	bool HasGroundContacts() const override;
	bool IsGroundEntity( int entityNum ) const override;
	bool IsGroundClipModel( int entityNum, int id ) const override;

	void SetPushed( int deltaTime ) override;
	const idVec3 &GetPushedLinearVelocity( const int id = 0 ) const override;
	const idVec3 &GetPushedAngularVelocity( const int id = 0 ) const override;

	void SetMaster( idEntity *master, const bool orientated = true ) override;

	const trace_t *GetBlockingInfo() const override;
	idEntity *GetBlockingEntity() const override;

	int GetLinearEndTime() const override;
	int GetAngularEndTime() const override;

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;

protected:
	idEntity             *self;     // entity using this physics object
	int                   clipMask; // contents the physics object collides with
	idVec3                gravityVector; // direction and magnitude of gravity
	idVec3                gravityNormal; // normalized direction of gravity
	idList<contactInfo_t> contacts;      // contacts with other physics objects

	// entities touching this physics object
	idList<contactEntity_t> contactEntities;

	// add ground contacts for the clip model
	void AddGroundContacts( const idClipModel *clipModel );
	// add contact entity links to contact entities
	void AddContactEntitiesForContacts();
	// active all contact entities
	void ActivateContactEntities();
	// returns true if the whole physics object is outside the world bounds
	bool IsOutsideWorld() const;
	// draw linear and angular velocity
	void DrawVelocity( int id, float linearScale, float angularScale ) const;
};
