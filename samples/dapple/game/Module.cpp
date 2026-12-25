// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenEdit.h"
#include "GardenGame.h"

/*
==============================================================================

    What the engine and the game know of each other

==============================================================================
*/

static idGardenGame gardenGame;
static idGardenEdit gardenEdit( gardenGame );

#ifdef GAME_DLL

idSys                   *sys = nullptr;
idCommon                *common = nullptr;
idCmdSystem             *cmdSystem = nullptr;
idCVarSystem            *cvarSystem = nullptr;
idFileSystem            *fileSystem = nullptr;
idNetworkSystem         *networkSystem = nullptr;
idRenderSystem          *renderSystem = nullptr;
idSoundSystem           *soundSystem = nullptr;
idRenderModelManager    *renderModelManager = nullptr;
idUserInterfaceManager  *uiManager = nullptr;
idDeclManager           *declManager = nullptr;
idAASFileManager        *AASFileManager = nullptr;
idCollisionModelManager *collisionModelManager = nullptr;
idCVar                  *idCVar::staticVars = nullptr;

#endif

idGame     *game = &gardenGame;
idGameEdit *gameEdit = &gardenEdit;

#ifdef GAME_DLL

/*
================
GetGameAPI
================
*/
extern "C" ID_GAME_API gameExport_t *GetGameAPI( gameImport_t *import ) {
	static gameExport_t gameExport;

	if ( import->version == GAME_API_VERSION ) {
		sys = import->sys;
		common = import->common;
		cmdSystem = import->cmdSystem;
		cvarSystem = import->cvarSystem;
		fileSystem = import->fileSystem;
		networkSystem = import->networkSystem;
		renderSystem = import->renderSystem;
		soundSystem = import->soundSystem;
		renderModelManager = import->renderModelManager;
		uiManager = import->uiManager;
		declManager = import->declManager;
		AASFileManager = import->AASFileManager;
		collisionModelManager = import->collisionModelManager;
	}

	idLib::sys = sys;
	idLib::common = common;
	idLib::cvarSystem = cvarSystem;
	idLib::fileSystem = fileSystem;

	gameExport.version = GAME_API_VERSION;
	gameExport.game = game;
	gameExport.gameEdit = gameEdit;
	return &gameExport;
}

#endif
