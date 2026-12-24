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

idTarget

Invisible entities that do one thing when they are triggered, mostly to the
entities that their "target" keys name. This base class does nothing by itself.
Most subclasses can be triggered again and again.

==============================================================================
*/

class idTarget : public idEntity {
public:
	CLASS_PROTOTYPE( idTarget );
};

/*
==============================================================================

idTarget_Remove

Removes its targets from the game, and then itself.

==============================================================================
*/

class idTarget_Remove : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_Remove );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_Show

Shows its hidden targets, and then removes itself.

==============================================================================
*/

class idTarget_Show : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_Show );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_Damage

Damages its targets with the damage decl "def_damage", at full strength wherever
they are.

==============================================================================
*/

class idTarget_Damage : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_Damage );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SessionCommand

Hands "command" to the session, which executes it after this game frame.

==============================================================================
*/

class idTarget_SessionCommand : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SessionCommand );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_EndLevel

Ends the level: the session loads "nextMap" after this game frame. With
"endOfGame" it unlocks the nightmare skill and leaves the game instead.

==============================================================================
*/

class idTarget_EndLevel : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_EndLevel );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_WaitForButton

Waits for the player to press attack, takes that press away from the weapon, and
then triggers its targets. Triggered while it waits, it stops waiting.

==============================================================================
*/

class idTarget_WaitForButton : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_WaitForButton );

	void Think() override;

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetGlobalShaderTime

Restarts the clock in the global shader parm "globalParm", so material
animations that count from that parm start now.

==============================================================================
*/

class idTarget_SetGlobalShaderTime : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetGlobalShaderTime );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetShaderParm

Sets the color and the shader parms of its targets. With "toggle", values of 0
and 1 swap each time.

==============================================================================
*/

class idTarget_SetShaderParm : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetShaderParm );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetShaderTime

Sets the time offset of its targets to now, which starts the animations of their
materials over. Works on lights, too.

==============================================================================
*/

class idTarget_SetShaderTime : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetShaderTime );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_FadeEntity

Fades its targets to its own color, in "fadetime" seconds. All of them start
from the color that the first one has.

==============================================================================
*/

class idTarget_FadeEntity : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_FadeEntity );

	idTarget_FadeEntity();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	idVec4 fadeFrom;
	int    fadeStart;
	int    fadeEnd;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_LightFadeIn

Fades the lights it targets in, in "fadetime" seconds.

==============================================================================
*/

class idTarget_LightFadeIn : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_LightFadeIn );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_LightFadeOut

Fades the lights it targets out, in "fadetime" seconds.

==============================================================================
*/

class idTarget_LightFadeOut : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_LightFadeOut );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_Give

Gives the player the items named by its "item" keys. They are spawned for that,
the map doesn't contain them.

==============================================================================
*/

class idTarget_Give : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_Give );

	void Spawn();

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_GiveEmail

Puts an e-mail into the player's PDA. A player without a PDA is only told that
one is needed.

==============================================================================
*/

class idTarget_GiveEmail : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_GiveEmail );

	void Spawn();

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetModel

Changes the model of its targets to "newmodel".

==============================================================================
*/

class idTarget_SetModel : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetModel );

	void Spawn();

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetInfluence

==============================================================================
*/

#ifdef _D3XP
struct SavedGui_t {
	SavedGui_t() {
		memset( gui, 0, sizeof( idUserInterface * ) * MAX_RENDERENTITY_GUI );
	};
	idUserInterface *gui[MAX_RENDERENTITY_GUI];
};
#endif

// Turns a part of the level into its hellish version for a while: lights,
// sounds, guis and static entities with "demonic" keys switch over, the view of
// the player can change, too. Affects its targets or everything within
// "radius", as found once at the start of the level.
//
// Restores all of it after "time" seconds, or the next time it is triggered if
// "triggerActivate" is set.
class idTarget_SetInfluence : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetInfluence );

	idTarget_SetInfluence();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Spawn();

private:
	void Event_Activate( idEntity *activator );
	void Event_RestoreInfluence();
	void Event_GatherEntities();
	void Event_Flash( float flash, int out );
	void Event_ClearFlash( float flash );
	void Think() override;

	idList<int>          lightList;
	idList<int>          guiList;
	idList<int>          soundList;
	idList<int>          genericList;
	float                flashIn;
	float                flashOut;
	float                delay;
	idStr                flashInSound;
	idStr                flashOutSound;
	idEntity            *switchToCamera;
	idInterpolate<float> fovSetting;
	bool                 soundFaded;
	bool                 restoreOnTrigger;

#ifdef _D3XP
	idList<SavedGui_t> savedGuiList;
#endif
};

/*
==============================================================================

idTarget_SetKeyVal

Changes spawn args of its targets while the game runs, from "keyval" keys of the
form "key;value". Only what an entity reads again later has an effect.

==============================================================================
*/

class idTarget_SetKeyVal : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetKeyVal );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetFov

Moves the player's field of view to "fov" in "time" seconds. It jumps back to
normal when it gets there.

==============================================================================
*/

class idTarget_SetFov : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetFov );

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

	void Think() override;

private:
	idInterpolate<int> fovSetting;

	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_SetPrimaryObjective

Sets the mission objective that the PDA shows.

==============================================================================
*/

class idTarget_SetPrimaryObjective : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_SetPrimaryObjective );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_LockDoor

Toggles the lock of the doors it targets. An open lock becomes "locked", 1 if
there is no such key.

==============================================================================
*/

class idTarget_LockDoor : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_LockDoor );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_CallObjectFunction

Calls the function "call" of its targets' script objects, each in a script
thread of its own.

==============================================================================
*/

class idTarget_CallObjectFunction : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_CallObjectFunction );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_EnableLevelWeapons

Allows or, with "disable", forbids weapons in the whole level. "weapon" is
selected when they come back.

==============================================================================
*/

class idTarget_EnableLevelWeapons : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_EnableLevelWeapons );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_Tip

Shows the player a tip. It stays for two seconds at least, and until the player
has walked away from it.

==============================================================================
*/

class idTarget_Tip : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_Tip );

	idTarget_Tip();

	void Spawn();

	void Save( idSaveGame *savefile ) const;
	void Restore( idRestoreGame *savefile );

private:
	idVec3 playerPos;

	void Event_Activate( idEntity *activator );
	void Event_TipOff();
	void Event_GetPlayerPos();
};

/*
==============================================================================

idTarget_GiveSecurity

Gives the player's PDA a security clearance.

==============================================================================
*/
class idTarget_GiveSecurity : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_GiveSecurity );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_RemoveWeapons

Takes the weapons in its "weapon" keys from all players, and leaves them with
their fists.

==============================================================================
*/
class idTarget_RemoveWeapons : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_RemoveWeapons );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_LevelTrigger

Remembers a trigger for another level: when the player gets to "levelName",
"triggerName" is triggered there.

==============================================================================
*/
class idTarget_LevelTrigger : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_LevelTrigger );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_EnableStamina

Turns the stamina of the player on or off, by changing the cvar pm_stamina.

==============================================================================
*/
class idTarget_EnableStamina : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_EnableStamina );

private:
	void Event_Activate( idEntity *activator );
};

/*
==============================================================================

idTarget_FadeSoundClass

Turns the sounds of the class "fadeClass" down by "fadeDB", or up with "fadeIn".
After "fadeDuration" seconds it turns class 0 up, whatever class it was.

==============================================================================
*/
class idTarget_FadeSoundClass : public idTarget {
public:
	CLASS_PROTOTYPE( idTarget_FadeSoundClass );

private:
	void Event_Activate( idEntity *activator );
	void Event_RestoreVolume();
};
