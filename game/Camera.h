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

Camera providing an alternative view of the level.

==============================================================================
*/

class idCamera : public idEntity {
public:
	ABSTRACT_PROTOTYPE( idCamera );

	void Spawn();
	virtual void GetViewParms( renderView_t *view ) = 0;
	renderView_t *GetRenderView() override;
	virtual void Stop() {};
};

/*
==============================================================================

idCameraView

A camera that stands still, or follows an entity or keeps it in view. Shows what
guis and monitors with a remote view display, or takes over the whole screen
when it is triggered.

==============================================================================
*/

class idCameraView : public idCamera {
public:
	CLASS_PROTOTYPE( idCameraView );
	idCameraView();

	// save games
	// archives object for save game file
	void Save( idSaveGame *savefile ) const;

	// unarchives object from save game file
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void GetViewParms( renderView_t *view ) override;
	void Stop() override;

protected:
	void Event_Activate( idEntity *activator );
	void Event_SetAttachments();
	void SetAttachment( idEntity **e, const char *p );
	float     fov;
	idEntity *attachedTo;
	idEntity *attachedView;
};

/*
==============================================================================

A camera which follows a path defined by an animation.

==============================================================================
*/

struct cameraFrame_t {
	idCQuat q;
	idVec3  t;
	float   fov;
};

class idCameraAnim : public idCamera {
public:
	CLASS_PROTOTYPE( idCameraAnim );

	idCameraAnim();
	~idCameraAnim() override;

	// save games
	// archives object for save game file
	void Save( idSaveGame *savefile ) const;

	// unarchives object from save game file
	void Restore( idRestoreGame *savefile );

	void Spawn();
	void GetViewParms( renderView_t *view ) override;

private:
	int                   threadNum;
	idVec3                offset;
	int                   frameRate;
	int                   starttime;
	int                   cycle;
	idList<int>           cameraCuts;
	idList<cameraFrame_t> camera;
	idEntityPtr<idEntity> activator;

	void Start();
	void Stop() override;
	void Think() override;

	void LoadAnim();
	void Event_Start();
	void Event_Stop();
	void Event_SetCallback();
	void Event_Activate( idEntity *activator );
};
