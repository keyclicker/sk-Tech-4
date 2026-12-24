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

  A light, with the lamp that it comes from if it has a model.

==============================================================================
*/

extern const idEventDef EV_Light_GetLightParm;
extern const idEventDef EV_Light_SetLightParm;
extern const idEventDef EV_Light_SetLightParms;

// Triggers dim it by one level and turn it on again after the last one. A lamp
// that takes damage breaks: it changes its model and goes out or flickers. The
// renderer has its own copy of the light, which Present updates.
class idLight : public idEntity {
public:
	CLASS_PROTOTYPE( idLight );

	idLight();
	~idLight() override;

	void Spawn();

	// archives object for save game file
	void Save( idSaveGame *savefile ) const;

	// unarchives object from save game file
	void Restore( idRestoreGame *savefile );

	void UpdateChangeableSpawnArgs( const idDict *source ) override;
	void Think() override;
	void FreeLightDef() override;
	bool GetPhysicsToSoundTransform( idVec3 &origin, idMat3 &axis ) override;
	void Present() override;

	void SaveState( idDict *args );
	void SetColor( float red, float green, float blue ) override;
	void SetColor( const idVec4 &color ) override;
	void GetColor( idVec3 &out ) const override;
	void GetColor( idVec4 &out ) const override;
	const idVec3 &GetBaseColor() const { return baseColor; }
	void SetShader( const char *shadername );
	void SetLightParm( int parmnum, float value );
	void SetLightParms( float parm0, float parm1, float parm2, float parm3 );
	void SetRadiusXYZ( float x, float y, float z );
	void SetRadius( float radius );
	void On();
	void Off();
	void Fade( const idVec4 &to, float fadeTime );
	void FadeOut( float time );
	void FadeIn( float time );
	void Killed( idEntity *inflictor, idEntity *attacker, int damage,
		const idVec3 &dir, int location ) override;
	void BecomeBroken( idEntity *activator );
	qhandle_t GetLightDefHandle() const { return lightDefHandle; }
	const renderLight_t &GetRenderLight() const { return renderLight; }

	// 0 is off, a light may take several hits or triggers until then
	int GetLevel() const { return currentLevel; }
	void SetLightParent( idEntity *lparent ) { lightParent = lparent; }
	void SetLightLevel();

	void ShowEditingDialog() override;

	enum {
		EVENT_BECOMEBROKEN = idEntity::EVENT_MAXEVENTS,
		EVENT_MAXEVENTS
	};

	void ClientPredictionThink() override;
	void WriteToSnapshot( idBitMsgDelta &msg ) const override;
	void ReadFromSnapshot( const idBitMsgDelta &msg ) override;
	bool ClientReceiveEvent(
		int event, int time, const idBitMsg &msg ) override;

private:
	renderLight_t renderLight;  // light presented to the renderer
	idVec3    localLightOrigin; // light origin relative to the physics origin
	idMat3    localLightAxis;   // light axis relative to physics axis
	qhandle_t lightDefHandle;   // handle to renderer light def
	idStr     brokenModel;
	int       levels;
	int       currentLevel;
	idVec3    baseColor;
	bool      breakOnTrigger;
	int       count;
	int       triggercount;
	idEntity *lightParent;
	idVec4    fadeFrom;
	idVec4    fadeTo;
	int       fadeStart;
	int       fadeEnd;
	bool      soundWasPlaying;

	void PresentLightDefChange();
	void PresentModelDefChange();

	void Event_SetShader( const char *shadername );
	void Event_GetLightParm( int parmnum );
	void Event_SetLightParm( int parmnum, float value );
	void Event_SetLightParms(
		float parm0, float parm1, float parm2, float parm3 );
	void Event_SetRadiusXYZ( float x, float y, float z );
	void Event_SetRadius( float radius );
	void Event_Hide();
	void Event_Show();
	void Event_On();
	void Event_Off();
	void Event_ToggleOnOff( idEntity *activator );
	void Event_SetSoundHandles();
	void Event_FadeOut( float time );
	void Event_FadeIn( float time );
};
