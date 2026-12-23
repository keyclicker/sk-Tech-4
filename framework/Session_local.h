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

    What the player sees between and around the levels: the menus, the
    loading screen, demos, saved games, and the frame that runs the game.

    There is one session. It is in a map (mapSpawned), plays a render demo
    (readDemo), loads something (insideExecuteMapChange) or is in none of
    these, then a menu or the console covers the screen. Any gui on top of
    that is guiActive.

==============================================================================
*/

struct logCmd_t {
	usercmd_t cmd;
	int       consistencyHash;
};

struct saveGameTime_t {
	int       index; // in the list of files
	ID_TIME_T timeStamp;
};

struct mapSpawnData_t {
	idDict serverInfo;
	idDict syncedCVars;
	idDict userInfo[MAX_ASYNC_CLIENTS];
	idDict persistentPlayerInfo[MAX_ASYNC_CLIENTS];

	// needed for tracking delta angles
	usercmd_t mapSpawnUsercmd[MAX_ASYNC_CLIENTS];
};

enum timeDemo_t {
	TD_NO,
	TD_YES,
	TD_YES_THEN_QUIT
};

const int USERCMD_PER_DEMO_FRAME = 2;

// one hour of single player, 15 minutes of four player
const int MAX_LOGGED_USERCMDS = 60 * 60 * 60;

class idSessionLocal : public idSession {
public:
	idSessionLocal();
	~idSessionLocal() override;

	void Init() override;

	void Shutdown() override;

	void Stop() override;

	void UpdateScreen( bool outOfSequence = true ) override;

	void PacifierUpdate() override;

	void Frame() override;
	bool IsFrameReady() override;

	bool IsPlaying() override;

	bool IsMultiplayer() override;

	bool ProcessEvent( const sysEvent_t *event ) override;

	void StartMenu( bool playIntro = false ) override;
	virtual void ExitMenu();
	void GuiFrameEvents() override;
	void SetGUI( idUserInterface *gui, HandleGuiCommand_t handle ) override;

	const char *MessageBox( msgBoxType_t type, const char *message,
		const char *title = nullptr, bool wait = false,
		const char *fire_yes = nullptr, const char *fire_no = nullptr,
		bool network = false ) override;
	void StopBox() override;
	void DownloadProgressBox( backgroundDownload_t *bgl, const char *title,
		int progress_start = 0, int progress_end = 100 ) override;
	void SetPlayingSoundWorld() override;

	void TimeHitch( int msec ) override;

	void ReadCDKey() override;
	void WriteCDKey() override;
	const char *GetCDKey( bool xp ) override;
	bool CheckKey(
		const char *key, bool netConnect, bool offline_valid[2] ) override;
	bool CDKeysAreValid( bool strict ) override;
	void ClearCDKey( bool valid[2] ) override;
	void SetCDKeyGuiVars() override;
	bool WaitingForGameAuth() override;
	void CDKeysAuthReply( bool valid, const char *auth_msg ) override;

	int GetSaveGameVersion() override;

	const char *GetCurrentMapName() override;

	//=====================================

	int GetLocalClientNum();

	void MoveToNewMap( const char *mapName );

	// loads a map and starts a new game on it
	void StartNewGame( const char *mapName, bool devmap = false );

	// called by Draw when the scene to scene wipe is still running
	void DrawWipeModel();
	void StartWipe( const char *materialName, bool hold = false );
	int NextFrameTic() const;
	void CompleteWipe();
	void ClearWipe();

	void ShowLoadingGui();

	void ScrubSaveGameFileName( idStr &saveFileName ) const;
	idStr GetAutoSaveName( const char *mapName ) const;

	bool LoadGame( const char *saveName );
	bool SaveGame( const char *saveName, bool autosave = false );

	const char *GetAuthMsg();

	//=====================================

	static idCVar com_showAngles;
	static idCVar com_showTics;
	static idCVar com_minTics;
	static idCVar com_fixedTic;
	static idCVar com_showDemo;
	static idCVar com_skipGameDraw;
	static idCVar com_aviDemoWidth;
	static idCVar com_aviDemoHeight;
	static idCVar com_aviDemoSamples;
	static idCVar com_aviDemoTics;
	static idCVar com_wipeSeconds;
	static idCVar com_guid;

	static idCVar gui_configServerRate;

	int timeHitch;

	idSoundWorld *menuSoundWorld; // so the game soundWorld can be muted

	// draw loading screen and update
	// screen on prints
	bool insideExecuteMapChange;
	bool reloadingSameMap;      // its media stays loaded
	bool autoSaveNewMap;        // when it's loaded
	int  finishMapChangeFrame;  // the first that may load
	int  bytesNeededForMapLoad; //

	// we don't want to redraw the loading screen for every single
	// console print that happens
	int lastPacifierTime;

	// this is the information required to be set before ExecuteMapChange() is
	// called, which can be saved off at any time with the following commands so
	// it can all be played back
	mapSpawnData_t mapSpawnData;
	idStr          currentMapName; // for checking reload on same level
	bool           mapSpawned;     // cleared on Stop()

	int numClients; // from serverInfo

	// each game tic adds one until it is full, for writeCmdDemo
	int      logIndex;
	logCmd_t loggedUsercmds[MAX_LOGGED_USERCMDS];

	bool insideUpdateScreen; // true while inside ::UpdateScreen()

	idFile *savegameFile; // open while a map is loaded from a saved game
	int     savegameVersion;

	idFile *cmdDemoFile; // if non-zero, we are reading commands from a file

	int  latchedTicNumber; // set to com_ticNumber each frame
	int  lastGameTic; // while latchedTicNumber > lastGameTic, run game frames
	int  lastDemoTic;
	bool syncNextGameFrame;

	// if true, screenshots will be taken and sound captured
	bool  aviCaptureMode;
	idStr aviDemoShortName; //
	float aviDemoFrameCount;
	int   aviTicStart;

	timeDemo_t   timeDemo;
	int          timeDemoStartTime;
	int          numDemoFrames; // for timeDemo and demoShot
	int          demoTimeOffset;
	renderView_t currentDemoRenderView;
	// the next one will be read when
	// com_frameTime + demoTimeOffset > currentDemoRenderView.

	// TODO: make this private (after sync networking removal and idnet tweaks)
	idUserInterface   *guiActive;
	HandleGuiCommand_t guiHandle;

	idUserInterface *guiMainMenu;
	idListGUI       *guiMainMenu_MapList; // easy map list handling
	idUserInterface *guiRestartMenu;
	idUserInterface *guiLoading;
	idUserInterface *guiIntro;
	idUserInterface *guiTest;
	idUserInterface *guiTakeNotes;

	idUserInterface *guiMsg;
	idUserInterface *guiMsgRestore; // store the calling GUI for restore
	idStr            msgFireBack[2];
	bool             msgRunning;
	int              msgRetIndex;
	bool             msgIgnoreButtons;

	bool waitingOnBind;

	const idMaterial *whiteMaterial;

	const idMaterial *wipeMaterial;
	int               wipeStartTic;
	int               wipeStopTic;
	bool              wipeHold;

	//=====================================
	void Clear();

	void DrawCmdGraph();
	void Draw();

	void WriteCmdDemo( const char *name );
	void StartPlayingCmdDemo( const char *demoName );
	void TimeCmdDemo( const char *demoName );
	void SaveCmdDemoToFile( idFile *file );
	void LoadCmdDemoFromFile( idFile *file );
	void StartRecordingRenderDemo( const char *name );
	void StopRecordingRenderDemo();
	void StartPlayingRenderDemo( idStr name );
	void StopPlayingRenderDemo();
	void CompressDemoFile( const char *scheme, const char *name );
	void TimeRenderDemo( const char *name, bool twice = false );
	void AVIRenderDemo( const char *name );
	void AVICmdDemo( const char *name );
	void AVIGame( const char *name );
	void BeginAVICapture( const char *name );
	void EndAVICapture();

	void AdvanceRenderDemo( bool singleFrameOnly );
	void CaptureAVIFrame();
	int LatchGameTics();
	void RunGameTic();

	void LoadLoadingGui( const char *mapName );
	void SetLoadingDemoText( const char *text );

	void DemoShot( const char *name );

	void TestGUI( const char *name );

	int GetBytesNeededForMapLoad( const char *mapName );
	void SetBytesNeededForMapLoad( const char *mapName, int bytesNeeded );

	// The whole change at once: unload, draw the loading screen, load
	void ExecuteMapChange( bool noFadeWipe = false );

	// The same for single player, and on to the game. Where nothing may wait,
	// the load runs two frames later: the loading screen has to be seen first,
	// and it can only be when the caller has returned.
	void StartMapChange( bool autoSave );
	void FinishMapChange();

	void BeginMapChange( bool noFadeWipe );
	void LoadMap();
	void UnloadMap();
	void CloseSaveGame();

	// return true if we actually waiting on an auth reply
	bool MaybeWaitOnCDKey();

	//------------------
	// Session_menu.cpp

	idStrList loadGameList;
	idStrList modsList;

	idUserInterface *GetActiveMenu();

	void DispatchCommand(
		idUserInterface *gui, const char *menuCommand, bool doIngame = true );
	void MenuEvent( const sysEvent_t *event );
	bool HandleSaveGameMenuCommand( idCmdArgs &args, int &icmd );
	void HandleInGameCommands( const char *menuCommand );
	void HandleMainMenuCommands( const char *menuCommand );
	void FillMapList();
	bool StartMultiplayer();
	void RestartSoundForSpeakers();
	void RunVideoCommand( const char *command );
	void RunMenuCommand( const char *command );
	void HandleIntroMenuCommands( const char *menuCommand );
	void HandleRestartMenuCommands( const char *menuCommand );
	void HandleMsgCommands( const char *menuCommand );
	void HandleNoteCommands( const char *menuCommand );
	void GetSaveGameList(
		idStrList &fileList, idList<saveGameTime_t> &fileTimes );
	void TakeNotes( const char *p, bool extended = false );
	void UpdateMPLevelShot();

	void SetSaveGameGuiVars();
	void SetMainMenuGuiVars();
	void SetModsMenuGuiVars();
	void SetMainMenuSkin();

private:
	bool BoxDialogSanityCheck();

	enum cdKeyState_t {
		CDKEY_UNKNOWN,  // need to perform checks on the key
		CDKEY_INVALID,  // that key is wrong
		CDKEY_OK,       // valid
		CDKEY_CHECKING, // sent a check request ( gameAuth only )
		CDKEY_NA        // does not apply, xp key when xp is not present
	};

	void EmitGameAuth();
	void CheckAuthTimeout();
	void SettleKeys( cdKeyState_t state );
	void EndGameAuth( cdKeyState_t state );

	static const int CDKEY_BUF_LEN = 17;
	static const int CDKEY_AUTH_TIMEOUT = 5000;

	char         cdkey[CDKEY_BUF_LEN];
	cdKeyState_t cdkey_state;
	char         xpkey[CDKEY_BUF_LEN];
	cdKeyState_t xpkey_state;
	int          authEmitTimeout;
	bool         authWaitBox;

	idStr authMsg;
};

extern idSessionLocal sessLocal;
