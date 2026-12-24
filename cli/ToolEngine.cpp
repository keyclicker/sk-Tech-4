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
	if ( needs > EDIT_NEEDS_FILES ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
			.message = "sk4 starts only the files of the engine so far" } );
	}

	if ( needs == EDIT_NEEDS_NOTHING || fileSystem->IsInitialized() ) {
		return {};
	}

	for ( const auto &[name, value] : variables ) {
		cvarSystem->SetCVarString( name.c_str(), value.c_str() );
	}

	// What somebody has in the folder for saved games doesn't belong to the
	// project, and whatever the engine writes does
	const char *devpath = cvarSystem->GetCVarString( "fs_devpath" );
	const char *basepath = cvarSystem->GetCVarString( "fs_basepath" );
	cvarSystem->SetCVarString( "fs_savepath", devpath[0] ? devpath : basepath );

	fileSystem->Init();
	return {};
}

std::vector<std::string> idToolEngine::TakeWarnings() {
	return toolCommon.TakeWarnings();
}
