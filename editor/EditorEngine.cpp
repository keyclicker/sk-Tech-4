// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "../framework/GameModule.h"
#include "EditorEngine.h"

/*
================
idEditorEngine::StartAll

In the order of idCommonLocal
================
*/
void idEditorEngine::StartAll( const editVariables_t &variables ) {
	// an entityDef would load the sounds and models of all that it names
	com_editors |= EDITOR_TOOL;

	StartFiles( variables );
	toolCommon.LoadLanguage(); // guis have texts of it
	cvarSystem->SetCVarBool( "image_preload", false );
	cvarSystem->SetCVarBool( "s_noSound", true );
	cvarSystem->SetCVarString( "r_backend", "webgpu" );

	eventLoop->Init();
	declManager->Init();
	renderSystem->Init();
	soundSystem->Init();
	renderSystem->InitOpenGL();
	uiManager->Init();

	// it registers the types and folders of its decls
	GameModule_Load();
	game->Init();
}

std::expected<void, editError_t> idEditorEngine::Start(
	editNeeds_t, const editVariables_t &variables ) {
	if ( hasStarted ) {
		return {};
	}
	if ( isBroken ) {
		return std::unexpected( editError_t{ .code = EDIT_ENGINE_BROKEN,
			.message = "the engine didn't start" } );
	}

	isBroken = true;
	StartAll( variables );
	isBroken = false;
	hasStarted = true;
	return {};
}

idEditorEngine::~idEditorEngine() {
	if ( !hasStarted ) {
		return;
	}
	game->Shutdown();
	GameModule_Unload();
	uiManager->Shutdown();
	soundSystem->Shutdown();
	renderSystem->Shutdown();
}
