// before idlib, which redefines functions of the C library as macros
#include <stdexcept>

#include "../idlib/precompiled.h"

/*
===============================================================================

	What idlib and the file classes need from the engine: messages go to
	stdout, errors are thrown, the rest does nothing.

===============================================================================
*/

class idCommonTest final : public idCommon {
public:
	void				Init( int, const char **, const char * ) override {}
	void				Shutdown() override {}
	void				Quit() override {}
	bool				IsInitialized() const override { return true; }
	void				Frame() override {}
	void				GUIFrame( bool, bool ) override {}
	void				Async() override {}
	void				StartupVariable( const char *, bool ) override {}
	void				InitTool( const toolFlag_t, const idDict * ) override {}
	void				ActivateTool( bool ) override {}
	void				WriteConfigToFile( const char * ) override {}
	void				WriteFlaggedCVarsToFile( const char *, int,
							const char * ) override {}
	void				BeginRedirect( char *, int,
							void (*)( const char * ) ) override {}
	void				EndRedirect() override {}
	void				SetRefreshOnPrint( bool ) override {}

	void				Printf( const char *fmt, ... ) override;
	void				VPrintf( const char *fmt, va_list arg ) override;
	void				DPrintf( const char *, ... ) override {}
	void				Warning( const char *fmt, ... ) override;
	void				DWarning( const char *, ... ) override {}
	void				PrintWarnings() override {}
	void				ClearWarnings( const char * ) override {}
	void				Error( const char *fmt, ... ) override;
	void				FatalError( const char *fmt, ... ) override;

	const idLangDict *	GetLanguageDict() override { return nullptr; }
	const char *		KeysFromBinding( const char * ) override { return ""; }
	const char *		BindingFromKey( const char * ) override { return ""; }
	int					ButtonState( int ) override { return 0; }
	int					KeyState( int ) override { return 0; }
};

void idCommonTest::VPrintf( const char *fmt, va_list arg ) {
	vprintf( fmt, arg );
}

void idCommonTest::Printf( const char *fmt, ... ) {
	va_list arg;

	va_start( arg, fmt );
	VPrintf( fmt, arg );
	va_end( arg );
}

void idCommonTest::Warning( const char *fmt, ... ) {
	va_list arg;

	printf( "WARNING: " );
	va_start( arg, fmt );
	VPrintf( fmt, arg );
	va_end( arg );
	printf( "\n" );
}

/*
================
ThrowError
================
*/
[[noreturn]] static void ThrowError( const char *fmt, va_list arg ) {
	char text[1024];

	idStr::vsnPrintf( text, sizeof( text ), fmt, arg );
	throw std::runtime_error( text );
}

void idCommonTest::Error( const char *fmt, ... ) {
	va_list arg;

	va_start( arg, fmt );
	ThrowError( fmt, arg );
}

void idCommonTest::FatalError( const char *fmt, ... ) {
	va_list arg;

	va_start( arg, fmt );
	ThrowError( fmt, arg );
}

static idCommonTest	commonTest;

idCommon *			common = &commonTest;
idFileSystem *		fileSystem = nullptr;

/*
================
Sys_FileTimeStamp
================
*/
ID_TIME_T Sys_FileTimeStamp( FILE * ) {
	return FILE_NOT_FOUND_TIMESTAMP;
}

// idlib finds the engine through these. Set before main, when the static
// strings and dictionaries of the tests are already in use
static const bool idLibConnected = [] {
	idLib::common = &commonTest;
	return true;
}();
