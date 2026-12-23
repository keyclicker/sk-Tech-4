// before idlib, which redefines functions of the C library as macros
#include <map>
#include <stdexcept>
#include <string>

#include "../idlib/precompiled.h"

#include "Test.h"

/*
===============================================================================

	What idlib and the file classes need from the engine: messages go to
	stdout, errors are thrown, files are in memory, the rest does nothing.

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
	void				WaitForTic() override {}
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

static int	numWarnings = 0;

void idCommonTest::Warning( const char *fmt, ... ) {
	va_list arg;

	numWarnings++;

	printf( "WARNING: " );
	va_start( arg, fmt );
	VPrintf( fmt, arg );
	va_end( arg );
	printf( "\n" );
}

int Test_NumWarnings() {
	return numWarnings;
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

/*
===============================================================================

	Files by name, in memory

===============================================================================
*/

class idFileSystemTest final : public idFileSystem {
public:
	void			Init() override {}
	void			Restart() override {}
	void			Shutdown( bool ) override {}
	bool			IsInitialized() const override { return true; }
	bool			PerformingCopyFiles() const override { return false; }
	idModList *		ListMods() override { return nullptr; }
	void			FreeModList( idModList * ) override {}
	idFileList *	ListFiles( const char *, const char *, bool, bool,
						const char * ) override { return nullptr; }
	idFileList *	ListFilesTree( const char *, const char *, bool,
						const char * ) override { return nullptr; }
	void			FreeFileList( idFileList * ) override {}
	const char *	OSPathToRelativePath( const char *path ) override {
						return path;
					}
	const char *	RelativePathToOSPath( const char *path,
						const char * ) override { return path; }
	const char *	BuildOSPath( const char *, const char *,
						const char *path ) override { return path; }
	void			CreateOSPath( const char * ) override {}
	bool			FileIsInPAK( const char * ) override { return false; }
	void			UpdatePureServerChecksums() override {}
	fsPureReply_t	SetPureServerChecksums( const int[ MAX_PURE_PAKS ],
						int[ MAX_PURE_PAKS ] ) override { return PURE_OK; }
	void			GetPureServerChecksums( int[ MAX_PURE_PAKS ] ) override {}
	void			SetRestartChecksums(
						const int[ MAX_PURE_PAKS ] ) override {}
	void			ClearPureChecksums() override {}
	int				ReadFile( const char *name, void **buffer,
						ID_TIME_T *timestamp ) override;
	void			FreeFile( void *buffer ) override { Mem_Free( buffer ); }
	int				WriteFile( const char *name, const void *buffer, int size,
						const char * ) override;
	void			RemoveFile( const char *name ) override {
						files.erase( name );
					}
	idFile *		OpenFileRead( const char *name, bool,
						const char * ) override;
	idFile *		OpenFileWrite( const char *name, const char * ) override;
	idFile *		OpenFileAppend( const char *, bool,
						const char * ) override { return nullptr; }
	idFile *		OpenFileByMode( const char *, fsMode_t ) override {
						return nullptr;
					}
	idFile *		OpenExplicitFileRead( const char *name ) override {
						return OpenFileRead( name, false, nullptr );
					}
	idFile *		OpenExplicitFileWrite( const char *name ) override {
						return OpenFileWrite( name, nullptr );
					}
	void			CloseFile( idFile *file ) override;
	void			BackgroundDownload( backgroundDownload_t * ) override {}
	void			ResetReadCount() override {}
	int				GetReadCount() override { return 0; }
	void			AddToReadCount( int ) override {}
	void			FindDLL( const char *, char[ MAX_OSPATH ] ) override {}
	void			ClearDirCache() override {}
	bool			HasD3XP() override { return false; }
	bool			RunningD3XP() override { return false; }
	void			CopyFile( const char *, const char * ) override {}
	int				ValidateDownloadPakForChecksum( int,
						char[ MAX_STRING_CHARS ] ) override { return 0; }
	idFile *		MakeTemporaryFile() override { return nullptr; }
	int				AddZipFile( const char * ) override { return 0; }
	findFile_t		FindFile( const char *, bool ) override {
						return FIND_NO;
					}
	int				GetNumMaps() override { return 0; }
	const idDict *	GetMapDecl( int ) override { return nullptr; }
	void			FindMapScreenshot( const char *, char *, int ) override {}
	bool			FilenameCompare( const char *a,
						const char *b ) const override {
						return idStr::IcmpPath( a, b ) != 0;
					}

	std::map<std::string, std::string>	files;

private:
	idFile *		written = nullptr;
};

int idFileSystemTest::ReadFile( const char *name, void **buffer,
		ID_TIME_T *timestamp ) {
	const auto file = files.find( name );

	if ( buffer ) {
		*buffer = nullptr;
	}
	if ( file == files.end() ) {
		return -1;
	}

	const std::string &text = file->second;
	if ( timestamp ) {
		*timestamp = FILE_NOT_FOUND_TIMESTAMP;
	}
	if ( buffer ) {
		*buffer = Mem_Alloc( text.size() + 1 );
		memcpy( *buffer, text.c_str(), text.size() + 1 );
	}
	return text.size();
}

int idFileSystemTest::WriteFile( const char *name, const void *buffer,
		int size, const char * ) {
	files[name].assign( static_cast<const char *>( buffer ), size );
	return size;
}

idFile *idFileSystemTest::OpenFileRead( const char *name, bool,
		const char * ) {
	const auto file = files.find( name );

	if ( file == files.end() ) {
		return nullptr;
	}
	const std::string &text = file->second;
	return new idFile_Memory( name, text.data(), text.size() );
}

idFile *idFileSystemTest::OpenFileWrite( const char *name, const char * ) {
	written = new idFile_Memory( name );
	return written;
}

// what was written becomes a file when it is closed
void idFileSystemTest::CloseFile( idFile *file ) {
	if ( file == written ) {
		const auto *memory = static_cast<idFile_Memory *>( file );

		WriteFile( file->GetName(), memory->GetDataPtr(), file->Length(),
			nullptr );
		written = nullptr;
	}
	delete file;
}

static idCommonTest		commonTest;
static idFileSystemTest	fileSystemTest;

idCommon *				common = &commonTest;
idFileSystem *			fileSystem = &fileSystemTest;

// a variable of the solvers registers itself. Nobody reads the list
idCVarSystem *			cvarSystem = nullptr;
idCVar *				idCVar::staticVars = nullptr;

void Test_WriteFile( const char *name, const char *text ) {
	fileSystemTest.WriteFile( name, text, strlen( text ), nullptr );
}

const char *Test_ReadFile( const char *name ) {
	return fileSystemTest.files[name].c_str();
}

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
	idLib::fileSystem = &fileSystemTest;
	return true;
}();
