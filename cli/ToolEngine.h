// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditSession.h"

/*
==============================================================================

    The engine in sk4

    idCommonLocal starts everything or nothing, and shuts it all down after
    an error. Here an idCommon of its own takes the place of it: only the
    parts that an operation needs are started, and an error is an exception
    that ends the operation. Warnings are kept for the answer, everything else
    goes to stderr, for those who asked for it.

==============================================================================
*/

class idToolCommon final : public idCommon {
public:
	explicit idToolCommon( bool isVerbose ) : isVerbose( isVerbose ) {}

	std::vector<std::string> TakeWarnings();

	// The English texts of the game, once there are files
	void LoadLanguage();

	void Printf( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	void VPrintf( const char *fmt, va_list arg ) override;
	void DPrintf( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	void Warning( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	void DWarning( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	[[noreturn]] void Error( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	[[noreturn]] void FatalError( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	[[noreturn]] void Quit() override;

	bool IsInitialized() const override { return true; }
	const idLangDict *GetLanguageDict() override { return &languageDict; }

	// there are no frames, no input and no configuration of the game
	void Init( int, const char **, const char * ) override {}
	void Shutdown() override {}
	void Frame() override {}
	void GUIFrame( bool, bool ) override {}
	void Async() override {}
	void StartupVariable( const char *, bool ) override {}
	void InitTool( const toolFlag_t, const idDict * ) override {}
	void WriteConfigToFile( const char * ) override {}
	void WriteFlaggedCVarsToFile( const char *, int, const char * ) override {}
	void BeginRedirect( char *, int, void ( * )( const char * ) ) override {}
	void EndRedirect() override {}
	void SetRefreshOnPrint( bool ) override {}
	void PrintWarnings() override {}
	void ClearWarnings( const char * ) override {}
	const char *KeysFromBinding( const char * ) override { return ""; }
	const char *BindingFromKey( const char * ) override { return ""; }
	int ButtonState( int ) override { return 0; }
	int KeyState( int ) override { return 0; }
	void WaitForTic() override {}

private:
	bool                     isVerbose;
	std::vector<std::string> warnings;
	idLangDict               languageDict;
};

class idToolEngine : public idEditEngine {
public:
	// Start what everything else is built on: idlib, commands and cvars. The
	// engine has one `common`, so there can be only one of these
	explicit idToolEngine( bool isVerbose );

	std::expected<void, editError_t> Start(
		editNeeds_t needs, const editVariables_t &variables ) override;
	std::vector<std::string> TakeWarnings() override;

protected:
	idToolCommon toolCommon;

	void StartFiles( const editVariables_t &variables );

private:
	bool hasDecls = false;

	void StartDecls();
};
