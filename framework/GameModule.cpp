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

#include "../idlib/precompiled.h"

#include "GameModule.h"

#ifdef __DOOM_DLL__
static uintptr_t gameDLL = 0;
#endif

/*
================
GameModule_Load
================
*/
void GameModule_Load() {
#ifdef __DOOM_DLL__
	char dllPath[MAX_OSPATH];

	gameImport_t gameImport;
	gameExport_t gameExport;
	GetGameAPI_t GetGameAPI;

	// a mod without code of its own runs the base game's
	const char *modules[] = {
		cvarSystem->GetCVarString( "fs_game" ),
		cvarSystem->GetCVarString( "fs_game_base" ),
		BASE_GAMEDIR,
	};

	dllPath[0] = '\0';
	for ( const char *name : modules ) {
		if ( name[0] && !dllPath[0] ) {
			fileSystem->FindDLL( name, dllPath );
		}
	}

	if ( !dllPath[0] ) {
		common->FatalError( "couldn't find game dynamic library" );
	}
	common->DPrintf( "Loading game DLL: '%s'\n", dllPath );
	gameDLL = sys->DLL_Load( dllPath );
	if ( !gameDLL ) {
		common->FatalError( "couldn't load game dynamic library" );
	}

	GetGameAPI = (GetGameAPI_t)Sys_DLL_GetProcAddress( gameDLL, "GetGameAPI" );
	if ( !GetGameAPI ) {
		Sys_DLL_Unload( gameDLL );
		gameDLL = 0;
		common->FatalError( "couldn't find game DLL API" );
	}

	gameImport.version = GAME_API_VERSION;
	gameImport.sys = ::sys;
	gameImport.common = ::common;
	gameImport.cmdSystem = ::cmdSystem;
	gameImport.cvarSystem = ::cvarSystem;
	gameImport.fileSystem = ::fileSystem;
	gameImport.networkSystem = ::networkSystem;
	gameImport.renderSystem = ::renderSystem;
	gameImport.soundSystem = ::soundSystem;
	gameImport.renderModelManager = ::renderModelManager;
	gameImport.uiManager = ::uiManager;
	gameImport.declManager = ::declManager;
	gameImport.AASFileManager = ::AASFileManager;
	gameImport.collisionModelManager = ::collisionModelManager;

	gameExport = *GetGameAPI( &gameImport );

	if ( gameExport.version != GAME_API_VERSION ) {
		Sys_DLL_Unload( gameDLL );
		gameDLL = 0;
		common->FatalError( "wrong game DLL API version" );
	}

	game = gameExport.game;
	gameEdit = gameExport.gameEdit;
#endif
}

/*
================
GameModule_Unload
================
*/
void GameModule_Unload() {
#ifdef __DOOM_DLL__
	if ( gameDLL ) {
		Sys_DLL_Unload( gameDLL );
		gameDLL = 0;
	}
	game = nullptr;
	gameEdit = nullptr;
#endif
}
