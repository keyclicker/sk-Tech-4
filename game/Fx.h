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

  Special effects.

==============================================================================
*/

// What a running effect knows about one action of its idDeclFX: the light and
// the model it shows, and what it did already.
struct idFXLocalAction {
	renderLight_t  renderLight;    // light presented to the renderer
	qhandle_t      lightDefHandle; // handle to renderer light def
	renderEntity_t renderEntity;   // used to present a model to the renderer
	int            modelDefHandle; // handle to static renderer model
	float          delay;
	int            particleSystem;
	int            start;
	bool           soundStarted;
	bool           shakeStarted;
	bool           decalDropped;
	bool           launched;
};

// Plays an idDeclFX in the world: lights, models, particles, sounds, decals and
// shakes, each at its time. Placed in a map, or started with StartFx by other
// entities, which don't keep it: unless it restarts, it removes itself when it
// is over.
class idEntityFx : public idEntity {
public:
	CLASS_PROTOTYPE( idEntityFx );

	idEntityFx();
	~idEntityFx() override;

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;
	void Setup( const char *fx );
	void Run( int time );
	void Start( int time );
	void Stop();
	int Duration();
	const char *Joint();

	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;
	void ClientPredictionThink() override;

	static idEntityFx *StartFx( const char *fx, const idVec3 *useOrigin,
		const idMat3 *useAxis, idEntity *ent, bool bind );

protected:
	void Event_Trigger( idEntity *activator );
	void Event_ClearFx();

	void CleanUp();
	void CleanUpSingleAction(
		const idFXSingleAction &fxaction, idFXLocalAction &laction );
	void ApplyFade( const idFXSingleAction &fxaction, idFXLocalAction &laction,
		const int time, const int actualStart );

	int started;
	int nextTriggerTime;

	// GetFX() should be called before using fxEffect as a pointer
	const idDeclFX         *fxEffect;
	idList<idFXLocalAction> actions;
	idStr                   systemName;
};

// An effect that also teleports whoever triggers it, to the place where this
// entity is.
class idTeleporter : public idEntityFx {
public:
	CLASS_PROTOTYPE( idTeleporter );

private:
	// teleporters to this location
	void Event_DoAction( idEntity *activator );
};
