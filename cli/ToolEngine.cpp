// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../sys/sys_tool.h"
#include "ToolEngine.h"

/*
==============================================================================

    idToolCommon

==============================================================================
*/

// as long as an idException takes
using message_t = char[MAX_STRING_CHARS];

#define FORMAT_MESSAGE( text, fmt )                         \
	do {                                                    \
		va_list arg;                                        \
		va_start( arg, fmt );                               \
		idStr::vsnPrintf( text, sizeof( text ), fmt, arg ); \
		va_end( arg );                                      \
	} while ( 0 )

std::vector<std::string> idToolCommon::TakeWarnings() {
	return std::exchange( warnings, {} );
}

void idToolCommon::LoadLanguage() {
	idFileList *files = fileSystem->ListFilesTree( "strings", ".lang", true );

	languageDict.Clear();
	for ( int i = 0; i < files->GetNumFiles(); i++ ) {
		const char *file = files->GetFile( i );
		if ( idStr::FindText( file, "/english", false ) != -1 ) {
			languageDict.Load( file, false );
		}
	}
	fileSystem->FreeFileList( files );
}

void idToolCommon::VPrintf( const char *fmt, va_list arg ) {
	if ( !isVerbose ) {
		return;
	}

	char text[MAX_STRING_CHARS * 4];
	idStr::vsnPrintf( text, sizeof( text ), fmt, arg );
	Sys_Printf( "%s", idStr::RemoveColors( text ) );
}

void idToolCommon::Printf( const char *fmt, ... ) {
	va_list arg;

	va_start( arg, fmt );
	VPrintf( fmt, arg );
	va_end( arg );
}

void idToolCommon::DPrintf( const char *fmt, ... ) {
	if ( com_developer.GetBool() ) {
		message_t text;

		FORMAT_MESSAGE( text, fmt );
		Printf( "%s", text );
	}
}

void idToolCommon::DWarning( const char *fmt, ... ) {
	if ( com_developer.GetBool() ) {
		message_t text;

		FORMAT_MESSAGE( text, fmt );
		Printf( "WARNING: %s\n", text );
	}
}

void idToolCommon::Warning( const char *fmt, ... ) {
	message_t text;

	FORMAT_MESSAGE( text, fmt );
	Printf( "WARNING: %s\n", text );
	warnings.emplace_back( text );
}

void idToolCommon::Error( const char *fmt, ... ) {
	message_t text;

	FORMAT_MESSAGE( text, fmt );
	Printf( "ERROR: %s\n", text );
	throw idException( text );
}

void idToolCommon::FatalError( const char *fmt, ... ) {
	message_t text;

	FORMAT_MESSAGE( text, fmt );
	Printf( "FATAL: %s\n", text );
	throw idEditFatalException( text );
}

void idToolCommon::Quit() {
	Sys_ExitTool( EXIT_SUCCESS );
}

/*
==============================================================================

    idToolEngine

==============================================================================
*/

idToolEngine::idToolEngine( bool isVerbose ) : toolCommon( isVerbose ) {
	common = &toolCommon;

	idLib::sys = sys;
	idLib::common = common;
	idLib::cvarSystem = cvarSystem;
	idLib::fileSystem = fileSystem;
	idLib::Init();

	cmdSystem->Init();
	cvarSystem->Init();
	idCVar::RegisterStaticVars();
}

/*
================
idToolEngine::Start
================
*/
std::expected<void, editError_t> idToolEngine::Start(
	editNeeds_t needs, const editVariables_t &variables ) {
	if ( needs >= EDIT_NEEDS_FILES && !fileSystem->IsInitialized() ) {
		StartFiles( variables );
	}
	if ( needs >= EDIT_NEEDS_DECLS && !hasDecls ) {
		StartDecls();
		hasDecls = true;
	}
	return {};
}

/*
================
idToolEngine::StartFiles
================
*/
void idToolEngine::StartFiles( const editVariables_t &variables ) {
	for ( const auto &[name, value] : variables ) {
		cvarSystem->SetCVarString( name.c_str(), value.c_str() );
	}

	// What somebody has in the folder for saved games doesn't belong to the
	// project, and whatever the engine writes does
	const char *devpath = cvarSystem->GetCVarString( "fs_devpath" );
	const char *basepath = cvarSystem->GetCVarString( "fs_basepath" );
	cvarSystem->SetCVarString( "fs_savepath", devpath[0] ? devpath : basepath );

	fileSystem->Init();
}

/*
================
idToolEngine::StartDecls

The decl manager and what the parsers ask for: images and models, which are
not drawn. The game would register the rest of the folders, and load what an
entityDef names
================
*/
void idToolEngine::StartDecls() {
	com_editors |= EDITOR_TOOL;
	cvarSystem->SetCVarBool( "image_preload", false );

	declManager->Init();
	renderSystem->Init();

	// these have their parser in the game, or none at all
	declManager->RegisterDeclType(
		"model", DECL_MODELDEF, idDeclAllocator<idDecl> );
	declManager->RegisterDeclType(
		"export", DECL_MODELEXPORT, idDeclAllocator<idDecl> );

	// those that it has already are left alone
	for ( const editDeclFolder_t &folder : EditDecl_Folders() ) {
		declManager->RegisterDeclFolder(
			folder.folder, folder.extension, folder.type );
	}
}

std::vector<std::string> idToolEngine::TakeWarnings() {
	return toolCommon.TakeWarnings();
}
