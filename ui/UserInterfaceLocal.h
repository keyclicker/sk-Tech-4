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

class idWindow;

// A gui file: the tree of windows below the desktop, and the state, which is
// how game and windows talk to each other. Counted by users, but only freed
// when a map has been loaded without it.
class idUserInterfaceLocal : public idUserInterface {
	friend class idUserInterfaceManagerLocal;

public:
	idUserInterfaceLocal();
	~idUserInterfaceLocal() override;

	const char *Name() const override;
	const char *Comment() const override;
	bool IsInteractive() const override;
	bool InitFromFile(
		const char *qpath, bool rebuild = true, bool cache = true ) override;
	const char *HandleEvent(
		const sysEvent_t *event, int time, bool *updateVisuals ) override;
	void HandleNamedEvent( const char *namedEvent ) override;
	void Redraw( int time ) override;
	void DrawCursor() override;
	const idDict &State() const override;
	void DeleteStateVar( const char *varName ) override;
	void SetStateString( const char *varName, const char *value ) override;
	void SetStateBool( const char *varName, const bool value ) override;
	void SetStateInt( const char *varName, const int value ) override;
	void SetStateFloat( const char *varName, const float value ) override;

	// Gets a gui state variable
	const char *GetStateString(
		const char *varName, const char *defaultString = "" ) const override;
	bool GetStateBool(
		const char *varName, const char *defaultString = "0" ) const override;
	int GetStateInt(
		const char *varName, const char *defaultString = "0" ) const override;
	float GetStateFloat(
		const char *varName, const char *defaultString = "0" ) const override;

	void StateChanged( int time, bool redraw ) override;
	const char *Activate( bool activate, int time ) override;
	void Trigger( int time ) override;
	void ReadFromDemoFile( class idDemoFile *f ) override;
	void WriteToDemoFile( class idDemoFile *f ) override;
	bool WriteToSaveGame( idFile *savefile ) const override;
	bool ReadFromSaveGame( idFile *savefile ) override;
	void SetKeyBindingNames() override;
	bool IsUniqued() const override { return uniqued; };
	void SetUniqued( bool b ) override { uniqued = b; };
	void SetCursor( float x, float y ) override;

	float CursorX() override { return cursorX; }
	float CursorY() override { return cursorY; }

	size_t Size();

	idDict *GetStateDict() { return &state; }

	const char *GetSourceFile() const { return source; }
	ID_TIME_T GetTimeStamp() const { return timeStamp; }

	idWindow *GetDesktop() const { return desktop; }
	void SetBindHandler( idWindow *win ) { bindHandler = win; }
	bool Active() const { return active; }
	int GetTime() const { return time; }
	void SetTime( int _time ) { time = _time; }

	void KeepLoaded() { keepLoaded = true; }
	bool IsKeptLoaded() const { return keepLoaded; }

	void ClearRefs() { refs = 0; }
	void AddRef() { refs++; }
	int GetRefs() { return refs; }

	void RecurseSetKeyBindingNames( idWindow *window );
	idStr &GetPendingCmd() { return pendingCmd; };
	idStr &GetReturnCmd() { return returnCmd; };

private:
	bool active;
	bool loading;
	bool interactive;
	bool uniqued;

	idDict    state;
	idWindow *desktop;
	idWindow *bindHandler;

	idStr     source;
	idStr     activateStr;
	idStr     pendingCmd;
	idStr     returnCmd;
	ID_TIME_T timeStamp;

	float cursorX;
	float cursorY;

	int time;

	int  refs;
	bool keepLoaded = false;
};

// Implements idUserInterfaceManager. All guis draw with its one device context.
class idUserInterfaceManagerLocal : public idUserInterfaceManager {
	friend class idUserInterfaceLocal;

public:
	void Init() override;
	void Shutdown() override;
	void Touch( const char *name ) override;
	void WritePrecacheCommands( idFile *f ) override;
	void SetSize( float width, float height ) override;
	void BeginLevelLoad() override;
	void EndLevelLoad() override;
	void Reload( bool all ) override;
	void ListGuis() const override;
	bool CheckGui( const char *qpath ) const override;
	idUserInterface *Alloc() const override;
	void DeAlloc( idUserInterface *gui ) override;
	idUserInterface *FindGui( const char *qpath, bool autoLoad = false,
		bool needInteractive = false, bool forceUnique = false ) override;
	void KeepLoaded( idUserInterface *gui ) override;
	idUserInterface *FindDemoGui( const char *qpath ) override;
	idListGUI *AllocListGUI() const override;
	void FreeListGUI( idListGUI *listgui ) override;

private:
	idRectangle     screenRect;
	idDeviceContext dc;

	idList<idUserInterfaceLocal *> guis;
	idList<idUserInterfaceLocal *> demoGuis;
};
