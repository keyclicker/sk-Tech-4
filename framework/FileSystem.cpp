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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"

#include "Unzip.h"

#include <algorithm>
#include <climits>
#include <string_view>

#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

/*
=============================================================================

DOOM FILESYSTEM

All of Doom's data access is through a hierarchical file system, but the
contents of the file system can be transparently merged from several sources.

A "relativePath" is a reference to game file data, which must include a
terminating zero.
"..", "\\", and ":" are explicitly illegal in qpaths to prevent any references
outside the Doom directory system.

The "base path" is the path to the directory holding all the game directories
and usually the executable. It defaults to the current directory, but can be
overridden with "+set fs_basepath c:\doom" on the command line. The base path
cannot be modified at all after startup.

The "save path" is the path to the directory where game files will be saved. It
defaults to the base path, but can be overridden with a "+set fs_savepath
c:\doom" on the command line. Any files that are created during the game (demos,
screenshots, etc.) will be created reletive to the save path.

The "cd path" is the path to an alternate hierarchy that will be searched if a
file is not located in the base path. A user can do a partial install that
copies some data to a base path created on their hard drive and leave the rest
on the cd. It defaults to the current directory, but it can be overridden with
"+set fs_cdpath g:\doom" on the command line.

The "dev path" is the path to an alternate hierarchy where the editors and tools
used during development (Radiant, AF editor, dmap, runAAS) will write files to.
It defaults to the cd path, but can be overridden with a "+set fs_devpath
c:\doom" on the command line.

If a user runs the game directly from a CD, the base path would be on the CD.
This should still function correctly, but all file writes will fail
(harmlessly).

The "base game" is the directory under the paths where data comes from by
default, and can be either "base" or "demo".

The "current game" may be the same as the base game, or it may be the name of
another directory under the paths that should be searched for files before
looking in the base game. The game directory is set with "+set fs_game myaddon"
on the command line. This is the basis for addons.

No other directories outside of the base game and current game will ever be
referenced by filesystem functions.

To save disk space and speed up file loading, directory trees can be collapsed
into zip files. The files use a ".pk4" extension to prevent users from unzipping
them accidentally, but otherwise they are simply normal zip files. A game
directory can have multiple zip files of the form "pak0.pk4", "pak1.pk4", etc.
Zip files are searched in decending order from the highest number to the lowest,
and will always take precedence over the filesystem. This allows a pk4
distributed as a patch to override all existing data.

With "+set fs_restrict 1" only configuration files, saves and the like are read
from directories, everything else has to be in a pk4.

If the "fs_copyfiles" cvar is set to 1, then every time a file is sourced from
the cd path, it will be copied over to the save path. This is a development aid
to help build test releases and to copy working sets of files.

If the "fs_copyfiles" cvar is set to 2, any file found in fs_cdpath that is
newer than it's fs_savepath version will be copied to fs_savepath (in addition
to the fs_copyfiles 1 behaviour).

If the "fs_copyfiles" cvar is set to 3, files from both basepath and cdpath will
be copied over to the save path. This is useful when copying working sets of
files mainly from base path with an additional cd path (which can be a slower
network drive for instance).

If the "fs_copyfiles" cvar is set to 4, files that exist in the cd path but NOT
the base path will be copied to the save path

NOTE: fs_copyfiles and case sensitivity. On fs_caseSensitiveOS 0 filesystems (
win32 ), the copied files may change casing when copied over.

The relative path "sound/newstuff/test.wav" would be searched for in the
following places:

for save path, dev path, base path, cd path:
    for current game, base game:
        search directory
        search zip files

downloaded files, to be written to save path + current game's directory

The filesystem can be safely shutdown and reinitialized with different
basedir / cddir / game combinations, but all other subsystems that rely on it
(sound, video) must also be forced to restart.


"fs_caseSensitiveOS":
This cvar is set on operating systems that use case sensitive filesystems (Linux
and OSX) It is a common situation to have the media reference filenames, whereas
the file on disc only matches in a case-insensitive way. When
"fs_caseSensitiveOS" is set, the filesystem will always do a case insensitive
search. IMPORTANT: This only applies to files, and not to directories. There is
no case-insensitive matching of directories. All directory names should be
lowercase, when "com_developer" is 1, the filesystem will warn when it catches
bad directory situations (regardless of the "fs_caseSensitiveOS" setting) When
bad casing in directories happen and "fs_caseSensitiveOS" is set, BuildOSPath
will attempt to correct the situation by forcing the path to lowercase. This
assumes the media is stored all lowercase.

"additional mod path search":
fs_game_base can be used to set an additional search path
in search order, fs_game, fs_game_base, BASEGAME
for instance to base a mod of D3 + D3XP assets, fs_game mymod, fs_game_base d3xp

=============================================================================
*/

using pureExclusionFunc_t = bool ( * )(
	const struct pureExclusion_t &excl, int l, const idStr &name );

struct pureExclusion_t {
	int                 nameLen;
	int                 extLen;
	const char         *name;
	const char         *ext;
	pureExclusionFunc_t func;
};

bool excludeExtension( const pureExclusion_t &excl, int l, const idStr &name ) {
	if ( l > excl.extLen
		&& !idStr::Icmp( name.c_str() + l - excl.extLen, excl.ext ) ) {
		return true;
	}
	return false;
}

bool excludePathPrefixAndExtension(
	const pureExclusion_t &excl, int l, const idStr &name ) {
	if ( l > excl.nameLen
		&& !idStr::Icmp( name.c_str() + l - excl.extLen, excl.ext )
		&& !name.IcmpPrefixPath( excl.name ) ) {
		return true;
	}
	return false;
}

bool excludeFullName( const pureExclusion_t &excl, int l, const idStr &name ) {
	if ( l == excl.nameLen && !name.Icmp( excl.name ) ) {
		return true;
	}
	return false;
}

static pureExclusion_t pureExclusions[] = {
	{ 0, 0, nullptr, "/", excludeExtension },
	{ 0, 0, nullptr, "\\", excludeExtension },
	{ 0, 0, nullptr, ".pda", excludeExtension },
	{ 0, 0, nullptr, ".gui", excludeExtension },
	{ 0, 0, nullptr, ".pd", excludeExtension },
	{ 0, 0, nullptr, ".lang", excludeExtension },
	{ 0, 0, "sound/VO", ".ogg", excludePathPrefixAndExtension },
	{ 0, 0, "sound/VO", ".wav", excludePathPrefixAndExtension },
	// add any special-case files or paths for pure servers here
	{ 0, 0, "sound/ed/marscity/vo_intro_cutscene.ogg", nullptr,
		excludeFullName },
	{ 0, 0, "sound/weapons/soulcube/energize_01.ogg", nullptr,
		excludeFullName },
	{ 0, 0, "sound/xian/creepy/vocal_fx", ".ogg",
		excludePathPrefixAndExtension },
	{ 0, 0, "sound/xian/creepy/vocal_fx", ".wav",
		excludePathPrefixAndExtension },
	{ 0, 0, "sound/feedback", ".ogg", excludePathPrefixAndExtension },
	{ 0, 0, "sound/feedback", ".wav", excludePathPrefixAndExtension },
	{ 0, 0, "guis/assets/mainmenu/chnote.tga", nullptr, excludeFullName },
	{ 0, 0, "sound/levels/alphalabs2/uac_better_place.ogg", nullptr,
		excludeFullName },
	{ 0, 0, "textures/bigchars.tga", nullptr, excludeFullName },
	{ 0, 0, "dds/textures/bigchars.dds", nullptr, excludeFullName },
	{ 0, 0, "fonts", ".tga", excludePathPrefixAndExtension },
	{ 0, 0, "dds/fonts", ".dds", excludePathPrefixAndExtension },
	{ 0, 0, "default.cfg", nullptr, excludeFullName },
	// russian zpak001.pk4
	{ 0, 0, "fonts", ".dat", excludePathPrefixAndExtension },
	{ 0, 0, "guis/temp.guied", nullptr, excludeFullName },
	{ 0, 0, nullptr, nullptr, nullptr },
};

// ensures that lengths for pure exclusions are correct
class idInitExclusions {
public:
	idInitExclusions() {
		for ( int i = 0; pureExclusions[i].func != nullptr; i++ ) {
			if ( pureExclusions[i].name ) {
				pureExclusions[i].nameLen =
					idStr::Length( pureExclusions[i].name );
			}
			if ( pureExclusions[i].ext ) {
				pureExclusions[i].extLen =
					idStr::Length( pureExclusions[i].ext );
			}
		}
	}
};

static idInitExclusions initExclusions;

static constexpr int PACK_HASH_SIZE = 1024;

struct fileInPack_t {
	zipEntry_t    entry; // the name is in lower case
	fileInPack_t *next;  // next file in the hash
};

enum pureStatus_t {
	PURE_UNKNOWN = 0, // need to run the pak through GetPackStatus

	// neutral regarding pureness. gets in the pure list if referenced
	PURE_NEUTRAL,

	PURE_ALWAYS, // always referenced - for pak* named files, unless NEVER
	PURE_NEVER   // VO paks. may be referenced, won't be in the pure lists
};

struct addonInfo_t {
	idList<int>         depends;
	std::vector<idDict> mapDecls;
};

struct pack_t {
	idStr   pakFilename; // c:\doom\base\pak0.pk4
	int     checksum = 0;
	int64_t length = 0;
	bool    referenced = false;

	// this is an addon pack - addon_search tells if it's 'active'
	bool addon = false;
	bool addon_search = false; // is in the search list
	bool isNew = false;        // for downloaded paks

	std::unique_ptr<addonInfo_t> addon_info;
	pureStatus_t                 pureStatus = PURE_UNKNOWN;

	std::vector<fileInPack_t> files; // never grows, the hash points into it
	fileInPack_t             *hashTable[PACK_HASH_SIZE] = {};
};

struct directory_t {
	idStr path;    // c:\doom
	idStr gamedir; // base
};

// one of the two is there
struct searchpath_t {
	std::unique_ptr<pack_t>      pack;
	std::unique_ptr<directory_t> dir;
};

struct fileCloser_t {
	void operator()( FILE *file ) const { fclose( file ); }
};

using filePtr_t = std::unique_ptr<FILE, fileCloser_t>;

// search flags when opening a file
static constexpr int FSFLAG_SEARCH_DIRS = 1 << 0;
static constexpr int FSFLAG_SEARCH_PAKS = 1 << 1;
static constexpr int FSFLAG_SEARCH_ADDONS = 1 << 2;

// 3 search path (fs_savepath fs_basepath fs_cdpath)
// + .jpg and .tga
static constexpr int MAX_CACHED_DIRS = 6;

static constexpr char ADDON_CONFIG[] = "addon.conf";

class idDEntry : public idStrList {
public:
	idDEntry() = default;
	virtual ~idDEntry() = default;

	bool Matches( const char *directory, const char *extension ) const;
	void Init(
		const char *directory, const char *extension, const idStrList &list );
	void Clear();

private:
	idStr directory;
	idStr extension;
};

class idFileSystemLocal : public idFileSystem {
public:
	void Init() override;
	virtual void StartBackgroundDownloadThread();
	void Restart() override;
	void Shutdown( bool reloading ) override;
	bool IsInitialized() const override;
	bool PerformingCopyFiles() const override;
	idModList *ListMods() override;
	void FreeModList( idModList *modList ) override;
	idFileList *ListFiles( const char *relativePath, const char *extension,
		bool sort = false, bool fullRelativePath = false,
		const char *gamedir = nullptr ) override;
	idFileList *ListFilesTree( const char *relativePath, const char *extension,
		bool sort = false, const char *gamedir = nullptr ) override;
	void FreeFileList( idFileList *fileList ) override;
	const char *OSPathToRelativePath( const char *OSPath ) override;
	const char *RelativePathToOSPath(
		const char *relativePath, const char *basePath ) override;
	const char *BuildOSPath(
		const char *base, const char *game, const char *relativePath ) override;
	void CreateOSPath( const char *OSPath ) override;
	bool FileIsInPAK( const char *relativePath ) override;
	void UpdatePureServerChecksums() override;
	fsPureReply_t SetPureServerChecksums(
		const int pureChecksums[MAX_PURE_PAKS],
		int       missingChecksums[MAX_PURE_PAKS] ) override;
	void GetPureServerChecksums( int checksums[MAX_PURE_PAKS] ) override;
	void SetRestartChecksums( const int pureChecksums[MAX_PURE_PAKS] ) override;
	void ClearPureChecksums() override;
	int ReadFile( const char *relativePath, void **buffer,
		ID_TIME_T *timestamp ) override;
	void FreeFile( void *buffer ) override;
	int WriteFile( const char *relativePath, const void *buffer, int size,
		const char *basePath = "fs_savepath" ) override;
	void RemoveFile( const char *relativePath ) override;
	virtual idFile *OpenFileReadFlags( const char *relativePath,
		int searchFlags, pack_t **foundInPak = nullptr,
		bool allowCopyFiles = true, const char *gamedir = nullptr );
	idFile *OpenFileRead( const char *relativePath, bool allowCopyFiles = true,
		const char *gamedir = nullptr ) override;
	idFile *OpenFileWrite( const char *relativePath,
		const char                    *basePath = "fs_savepath" ) override;
	idFile *OpenFileAppend( const char *relativePath, bool sync = false,
		const char *basePath = "fs_basepath" ) override;
	idFile *OpenFileByMode( const char *relativePath, fsMode_t mode ) override;
	idFile *OpenExplicitFileRead( const char *OSPath ) override;
	idFile *OpenExplicitFileWrite( const char *OSPath ) override;
	void CloseFile( idFile *f ) override;
	void BackgroundDownload( backgroundDownload_t *bgl ) override;
	void ResetReadCount() override { readCount = 0; }
	void AddToReadCount( int c ) override { readCount += c; }
	int GetReadCount() override { return readCount; }
	void FindDLL( const char *basename, char dllPath[MAX_OSPATH] ) override;
	void ClearDirCache() override;
	bool HasD3XP() override;
	bool RunningD3XP() override;
	void CopyFile( const char *fromOSPath, const char *toOSPath ) override;
	int ValidateDownloadPakForChecksum(
		int checksum, char path[MAX_STRING_CHARS] ) override;
	idFile *MakeTemporaryFile() override;
	int AddZipFile( const char *path ) override;
	findFile_t FindFile( const char *path, bool scheduleAddons ) override;
	int GetNumMaps() override;
	const idDict *GetMapDecl( int i ) override;
	void FindMapScreenshot( const char *path, char *buf, int len ) override;
	bool FilenameCompare( const char *s1, const char *s2 ) const override;

	static void Dir_f( const idCmdArgs &args );
	static void DirTree_f( const idCmdArgs &args );
	static void Path_f( const idCmdArgs &args );
	static void TouchFile_f( const idCmdArgs &args );
	static void TouchFileList_f( const idCmdArgs &args );

private:
	friend THREAD_RETURN_TYPE BackgroundDownloadThread( void *parms );

	std::vector<searchpath_t> searchPaths;
	std::vector<searchpath_t> addonPaks; // not loaded up, but we saw them

	int   readCount = 0; // total bytes read
	idStr gameFolder;    // this will be a single name without separators

	idDict mapDict; // for GetMapDecl

	static idCVar fs_debug;
	static idCVar fs_restrict;
	static idCVar fs_copyfiles;
	static idCVar fs_basepath;
	static idCVar fs_savepath;
	static idCVar fs_cdpath;
	static idCVar fs_devpath;
	static idCVar fs_game;
	static idCVar fs_game_base;
	static idCVar fs_caseSensitiveOS;
	static idCVar fs_searchAddons;

	backgroundDownload_t *backgroundDownloads = nullptr;
	xthreadInfo           backgroundThread = {};

	idList<pack_t *> serverPaks;

	// set to true once a file was loaded from a directory - can't switch to
	// pure anymore
	bool loadedFileFromDir = false;

	// used during a restart to set things in right order
	idList<int> restartChecksums;

	// list of checksums that should go to the search list directly ( for
	// restarts )
	idList<int> addonChecksums;

	idDEntry dir_cache[MAX_CACHED_DIRS]; // fifo
	int      dir_cache_index = 0;
	int      dir_cache_count = 0;

	int d3xp = 0; // 0: didn't check, -1: not installed, 1: installed

	void ReplaceSeparators( idStr &path, char sep = PATHSEPERATOR_CHAR );
	int HashFileName( const char *fname ) const;
	int ListOSFiles(
		const char *directory, const char *extension, idStrList &list );
	FILE *OpenOSFile( const char *name, const char *mode,
		idStr *caseSensitiveName = nullptr );
	FILE *OpenOSFileCorrectName( idStr &path, const char *mode );
	std::unique_ptr<idFile_Permanent> OpenPermanentFile(
		const char *name, const char *OSPath, const char *openMode, int mode );
	idFile_Permanent *OpenForWriting( const char *relativePath,
		const char *basePath, const char *openMode, int mode );
	void CopyFoundFile(
		const char *OSPath, const char *relativePath, const directory_t &dir );
	idFile *OpenFromDirectory(
		const directory_t &dir, const char *relativePath, bool allowCopyFiles );
	idFile *OpenFromPack( const pack_t &pak, const char *relativePath );
	// false for the paks that a pure server doesn't have
	bool PackIsAllowed( pack_t &pak );
	int AddUnique(
		const char *name, idStrList &list, idHashIndex &hashIndex ) const;
	void GetExtensionList(
		const char *extension, idStrList &extensionList ) const;
	int GetFileList( const char *relativePath, const idStrList &extensions,
		idStrList &list, idHashIndex &hashIndex, bool fullRelativePath,
		const char *gamedir = nullptr );

	int GetFileListTree( const char *relativePath, const idStrList &extensions,
		idStrList &list, idHashIndex &hashIndex,
		const char *gamedir = nullptr );
	std::unique_ptr<pack_t> LoadZipFile( const char *zipfile );
	void AddGameDirectory( const char *path, const char *dir );
	void SetupGameDirectories( const char *gameName );
	void SelectDemo();
	void Startup();
	void SelectAddons();
	void OrderPurePaks();
	[[noreturn]] void FailPureRestart();
	// some files can be obtained from directories without compromising si_pure
	bool FileAllowedFromDir( const char *path );
	// searches all the paks, no pure check
	pack_t *GetPackForChecksum( int checksum, bool searchAddons = false );
	idFile_InZip *ReadFileFromZip( const pack_t &pak,
		const fileInPack_t &pakFile, const char *relativePath );
	pureStatus_t GetPackStatus( pack_t *pak );
	std::unique_ptr<addonInfo_t> ParseAddonDef( const char *buf, int len );
	void FollowAddonDependencies( pack_t *pak );
};

idCVar idFileSystemLocal::fs_restrict(
	"fs_restrict", "", CVAR_SYSTEM | CVAR_INIT | CVAR_BOOL, "" );
idCVar idFileSystemLocal::fs_debug( "fs_debug", "0", CVAR_SYSTEM | CVAR_INTEGER,
	"", 0, 2, idCmdSystem::ArgCompletion_Integer<0, 2> );
idCVar idFileSystemLocal::fs_copyfiles( "fs_copyfiles", "0",
	CVAR_SYSTEM | CVAR_INIT | CVAR_INTEGER, "", 0, 4,
	idCmdSystem::ArgCompletion_Integer<0, 3> );
idCVar idFileSystemLocal::fs_basepath(
	"fs_basepath", "", CVAR_SYSTEM | CVAR_INIT, "" );
idCVar idFileSystemLocal::fs_savepath(
	"fs_savepath", "", CVAR_SYSTEM | CVAR_INIT, "" );
idCVar idFileSystemLocal::fs_cdpath(
	"fs_cdpath", "", CVAR_SYSTEM | CVAR_INIT, "" );
idCVar idFileSystemLocal::fs_devpath(
	"fs_devpath", "", CVAR_SYSTEM | CVAR_INIT, "" );
idCVar idFileSystemLocal::fs_game(
	"fs_game", "", CVAR_SYSTEM | CVAR_INIT | CVAR_SERVERINFO, "mod path" );
idCVar idFileSystemLocal::fs_game_base( "fs_game_base", "",
	CVAR_SYSTEM | CVAR_INIT | CVAR_SERVERINFO,
	"alternate mod path, searched after the main fs_game path, before the "
	"basedir" );
idCVar idFileSystemLocal::fs_caseSensitiveOS(
	"fs_caseSensitiveOS", "1", CVAR_SYSTEM | CVAR_BOOL, "" );
idCVar idFileSystemLocal::fs_searchAddons( "fs_searchAddons", "0",
	CVAR_SYSTEM | CVAR_BOOL,
	"search all addon pk4s ( disables addon functionality )" );

idFileSystemLocal fileSystemLocal;
idFileSystem     *fileSystem = &fileSystemLocal;

/*
================
IsSafePath

A path from the game data may not leave the directories it is relative to. They
are always put in front of it, so "c:" or "//limbo" do no harm
================
*/
static bool IsSafePath( const char *relativePath ) {
	return !strstr( relativePath, ".." ) && !strstr( relativePath, "::" );
}

/*
================
SkipLeadingSlash

Relative paths are not supposed to have one
================
*/
static const char *SkipLeadingSlash( const char *relativePath ) {
	const bool hasSlash = relativePath[0] == '/' || relativePath[0] == '\\';
	return hasSlash ? relativePath + 1 : relativePath;
}

/*
================
idFileSystemLocal::HashFileName

return a hash value for the filename
================
*/
int idFileSystemLocal::HashFileName( const char *fname ) const {
	int  i;
	int  hash;
	char letter;

	hash = 0;
	i = 0;
	while ( fname[i] != '\0' ) {
		letter = idStr::ToLower( fname[i] );
		if ( letter == '.' ) {
			break; // don't include extension
		}
		if ( letter == '\\' ) {
			letter = '/'; // damn path names
		}
		hash += (int)( letter ) * ( i + 119 );
		i++;
	}
	hash &= ( PACK_HASH_SIZE - 1 );
	return hash;
}

/*
===========
idFileSystemLocal::FilenameCompare

Ignore case and separator char distinctions
===========
*/
bool idFileSystemLocal::FilenameCompare(
	const char *s1, const char *s2 ) const {
	int c1, c2;

	do {
		c1 = *s1++;
		c2 = *s2++;

		if ( c1 >= 'a' && c1 <= 'z' ) {
			c1 -= ( 'a' - 'A' );
		}
		if ( c2 >= 'a' && c2 <= 'z' ) {
			c2 -= ( 'a' - 'A' );
		}

		if ( c1 == '\\' || c1 == ':' ) {
			c1 = '/';
		}
		if ( c2 == '\\' || c2 == ':' ) {
			c2 = '/';
		}

		if ( c1 != c2 ) {
			return true; // strings not equal
		}
	} while ( c1 );

	return false; // strings are equal
}

/*
================
idFileSystemLocal::OpenOSFile
optional caseSensitiveName is set to case sensitive file name as found on disc
(fs_caseSensitiveOS only)
================
*/
FILE *idFileSystemLocal::OpenOSFile(
	const char *fileName, const char *mode, idStr *caseSensitiveName ) {
	int       i;
	FILE     *fp;
	idStr     fpath, entry;
	idStrList list;

	// some systems will let you fopen a directory
	struct stat buf;
	if ( stat( fileName, &buf ) != -1 && !S_ISREG( buf.st_mode ) ) {
		return nullptr;
	}
	fp = fopen( fileName, mode );
	if ( !fp && fs_caseSensitiveOS.GetBool() ) {
		fpath = fileName;
		fpath.StripFilename();
		fpath.StripTrailing( PATHSEPERATOR_CHAR );
		if ( ListOSFiles( fpath, nullptr, list ) == -1 ) {
			return nullptr;
		}

		for ( i = 0; i < list.Num(); i++ ) {
			entry = fpath + PATHSEPERATOR_CHAR + list[i];
			if ( !entry.Icmp( fileName ) ) {
				fp = fopen( entry, mode );
				if ( fp ) {
					if ( caseSensitiveName ) {
						*caseSensitiveName = entry;
						caseSensitiveName->StripPath();
					}
					if ( fs_debug.GetInteger() ) {
						common->Printf( "idFileSystemLocal::OpenFileRead: "
										"changed %s to %s\n",
							fileName, entry.c_str() );
					}
					break;
				} else {
					// not supposed to happen if ListOSFiles is doing it's job
					// correctly
					common->Warning( "idFileSystemLocal::OpenFileRead: "
									 "fs_caseSensitiveOS 1 could not open %s",
						entry.c_str() );
				}
			}
		}
	} else if ( caseSensitiveName ) {
		*caseSensitiveName = fileName;
		caseSensitiveName->StripPath();
	}
	return fp;
}

/*
================
idFileSystemLocal::OpenOSFileCorrectName
================
*/
FILE *idFileSystemLocal::OpenOSFileCorrectName(
	idStr &path, const char *mode ) {
	idStr caseName;
	FILE *f = OpenOSFile( path.c_str(), mode, &caseName );
	if ( f ) {
		path.StripFilename();
		path += PATHSEPERATOR_STR;
		path += caseName;
	}
	return f;
}

/*
================
OSFileLength

Files have an int for their length in all of the engine, -1 is a file that
doesn't fit
================
*/
static int OSFileLength( FILE *file, const char *name ) {
	struct stat info;

	if ( fstat( fileno( file ), &info ) == -1 ) {
		return -1;
	}
	if ( info.st_size > INT_MAX ) {
		common->Warning( "%s has more than 2 GB", name );
		return -1;
	}
	return static_cast<int>( info.st_size );
}

/*
================
idFileSystemLocal::OpenPermanentFile

An idFile for a file of the OS, null if there is none
================
*/
std::unique_ptr<idFile_Permanent> idFileSystemLocal::OpenPermanentFile(
	const char *name, const char *OSPath, const char *openMode, int mode ) {
	FILE *fp = OpenOSFile( OSPath, openMode );
	if ( !fp ) {
		return nullptr;
	}

	auto file = std::make_unique<idFile_Permanent>();
	file->o = fp;
	file->name = name;
	file->fullPath = OSPath;
	file->mode = mode;
	file->fileSize = OSFileLength( fp, OSPath );
	return file->fileSize < 0 ? nullptr : std::move( file );
}

/*
============
idFileSystemLocal::CreateOSPath

Creates any directories needed to store the given filename
============
*/
void idFileSystemLocal::CreateOSPath( const char *OSPath ) {
	char *ofs;

	// make absolutely sure that it can't back up the path
	// FIXME: what about c: ?
	if ( strstr( OSPath, ".." ) || strstr( OSPath, "::" ) ) {
#ifdef _DEBUG
		common->DPrintf( "refusing to create relative path \"%s\"\n", OSPath );
#endif
		return;
	}

	idStr path( OSPath );
	for ( ofs = &path[1]; *ofs; ofs++ ) {
		if ( *ofs == PATHSEPERATOR_CHAR ) {
			// create the directory
			*ofs = 0;
			Sys_Mkdir( path );
			*ofs = PATHSEPERATOR_CHAR;
		}
	}
}

/*
=================
idFileSystemLocal::CopyFile

Copy a fully specified file from one place to another
=================
*/
void idFileSystemLocal::CopyFile(
	const char *fromOSPath, const char *toOSPath ) {
	common->Printf( "copy %s to %s\n", fromOSPath, toOSPath );

	const filePtr_t from( OpenOSFile( fromOSPath, "rb" ) );
	if ( !from ) {
		return;
	}

	CreateOSPath( toOSPath );
	filePtr_t to( OpenOSFile( toOSPath, "wb" ) );
	if ( !to ) {
		common->Printf( "could not create destination file\n" );
		return;
	}

	std::vector<byte> buffer( 1 << 16 );
	size_t            size;

	while (
		( size = fread( buffer.data(), 1, buffer.size(), from.get() ) ) > 0 ) {
		if ( fwrite( buffer.data(), 1, size, to.get() ) != size ) {
			break;
		}
	}

	// some of it may only be written now
	const bool written = !ferror( to.get() ) && fclose( to.release() ) == 0;
	if ( ferror( from.get() ) || !written ) {
		common->FatalError( "could not copy %s to %s", fromOSPath, toOSPath );
	}
}

/*
====================
idFileSystemLocal::ReplaceSeparators

Fix things up differently for win/unix/mac
====================
*/
void idFileSystemLocal::ReplaceSeparators( idStr &path, char sep ) {
	char *s;

	for ( s = &path[0]; *s; s++ ) {
		if ( *s == '/' || *s == '\\' ) {
			*s = sep;
		}
	}
}

/*
===================
idFileSystemLocal::BuildOSPath
===================
*/
const char *idFileSystemLocal::BuildOSPath(
	const char *base, const char *game, const char *relativePath ) {
	static char OSPath[MAX_STRING_CHARS];
	idStr       newPath;

	if ( fs_caseSensitiveOS.GetBool() || com_developer.GetBool() ) {
		// extract the path, make sure it's all lowercase
		idStr testPath, fileName;

		sprintf( testPath, "%s/%s", game, relativePath );
		testPath.StripFilename();

		if ( testPath.HasUpper() ) {
			common->Warning(
				"Non-portable: path contains uppercase characters: %s",
				testPath.c_str() );

			// attempt a fixup on the fly
			if ( fs_caseSensitiveOS.GetBool() ) {
				testPath.ToLower();
				fileName = relativePath;
				fileName.StripPath();
				sprintf( newPath, "%s/%s/%s", base, testPath.c_str(),
					fileName.c_str() );
				ReplaceSeparators( newPath );
				common->DPrintf( "Fixed up to %s\n", newPath.c_str() );
				idStr::Copynz( OSPath, newPath, sizeof( OSPath ) );
				return OSPath;
			}
		}
	}

	idStr strBase = base;
	strBase.StripTrailing( '/' );
	strBase.StripTrailing( '\\' );
	sprintf( newPath, "%s/%s/%s", strBase.c_str(), game, relativePath );
	ReplaceSeparators( newPath );
	idStr::Copynz( OSPath, newPath, sizeof( OSPath ) );
	return OSPath;
}

/*
================
FindDirectoryName

Look for a complete name between two separators
================
*/
static const char *FindDirectoryName( const char *path, const char *name ) {
	const auto isSeparator = []( char c ) { return c == '/' || c == '\\'; };
	const int  length = idStr::Length( name );

	if ( !length ) {
		return nullptr;
	}

	for ( const char *found = strstr( path, name ); found;
		found = strstr( found + 1, name ) ) {
		if ( found > path && isSeparator( found[-1] )
			&& isSeparator( found[length] ) ) {
			return found;
		}
	}
	return nullptr;
}

/*
================
idFileSystemLocal::OSPathToRelativePath

takes a full OS path, as might be found in data from a media creation
program, and converts it to a relativePath by stripping off directories

Returns an empty string if the osPath tree doesn't match any of the existing
search paths.

================
*/
const char *idFileSystemLocal::OSPathToRelativePath( const char *OSPath ) {
	static char relativePath[MAX_STRING_CHARS];

	// search for anything with "base" in it
	// Ase files from max may have the form of:
	// "//Purgatory/purgatory/doom/base/models/mapobjects/bitch/hologirl.tga"
	// which won't match any of our drive letter based search paths
	for ( const char *game :
		{ BASE_GAMEDIR, fs_game.GetString(), fs_game_base.GetString() } ) {
		const char *directory = FindDirectoryName( OSPath, game );
		if ( !directory ) {
			continue;
		}

		const char *separator = strchr( directory, '/' );
		if ( !separator ) {
			separator = strchr( directory, '\\' );
		}

		idStr::Copynz( relativePath, separator + 1, sizeof( relativePath ) );
		if ( fs_debug.GetInteger() > 1 ) {
			common->Printf(
				"idFileSystem::OSPathToRelativePath: %s becomes %s\n", OSPath,
				relativePath );
		}
		return relativePath;
	}

	common->Warning(
		"idFileSystem::OSPathToRelativePath failed on %s", OSPath );
	relativePath[0] = '\0';
	return relativePath;
}

/*
=====================
idFileSystemLocal::RelativePathToOSPath

Returns a fully qualified path that can be used with stdio libraries
=====================
*/
const char *idFileSystemLocal::RelativePathToOSPath(
	const char *relativePath, const char *basePath ) {
	const char *path = cvarSystem->GetCVarString( basePath );
	if ( !path[0] ) {
		path = fs_savepath.GetString();
	}
	return BuildOSPath( path, gameFolder, relativePath );
}

/*
=================
idFileSystemLocal::RemoveFile
=================
*/
void idFileSystemLocal::RemoveFile( const char *relativePath ) {
	idStr OSPath;

	if ( !IsSafePath( relativePath ) ) {
		common->Warning( "refusing to remove '%s'", relativePath );
		return;
	}

	if ( fs_devpath.GetString()[0] ) {
		OSPath =
			BuildOSPath( fs_devpath.GetString(), gameFolder, relativePath );
		remove( OSPath );
	}

	OSPath = BuildOSPath( fs_savepath.GetString(), gameFolder, relativePath );
	remove( OSPath );

	ClearDirCache();
}

/*
================
idFileSystemLocal::PackIsAllowed
================
*/
bool idFileSystemLocal::PackIsAllowed( pack_t &pak ) {
	if ( !serverPaks.Num() ) {
		return true;
	}

	// localization files may differ
	return GetPackStatus( &pak ) == PURE_NEVER || serverPaks.Find( &pak );
}

/*
================
idFileSystemLocal::FileIsInPAK
================
*/
bool idFileSystemLocal::FileIsInPAK( const char *relativePath ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !relativePath ) {
		common->FatalError( "idFileSystemLocal::FileIsInPAK: NULL "
							"'relativePath' parameter passed\n" );
	}

	relativePath = SkipLeadingSlash( relativePath );
	if ( !IsSafePath( relativePath ) ) {
		return false;
	}

	const int hash = HashFileName( relativePath );

	for ( const searchpath_t &search : searchPaths ) {
		if ( !search.pack || !search.pack->hashTable[hash]
			|| !PackIsAllowed( *search.pack ) ) {
			continue;
		}

		for ( const fileInPack_t *pakFile = search.pack->hashTable[hash];
			pakFile; pakFile = pakFile->next ) {
			// case and separator insensitive comparisons
			if ( !FilenameCompare( pakFile->entry.name, relativePath ) ) {
				return true;
			}
		}
	}
	return false;
}

/*
============
idFileSystemLocal::ReadFile

Filename are relative to the search path
a null buffer will just return the file length and time without loading
timestamp can be NULL if not required
============
*/
int idFileSystemLocal::ReadFile(
	const char *relativePath, void **buffer, ID_TIME_T *timestamp ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !relativePath || !relativePath[0] ) {
		common->FatalError( "idFileSystemLocal::ReadFile with empty name\n" );
	}

	if ( timestamp ) {
		*timestamp = FILE_NOT_FOUND_TIMESTAMP;
	}

	if ( buffer ) {
		*buffer = nullptr;
	}

	// the journal has the contents of the configuration files too
	const int journalLevel = buffer && eventLoop
			&& std::string_view( relativePath ).ends_with( ".cfg" )
		? eventLoop->JournalLevel()
		: 0;

	if ( journalLevel == 2 ) {
		int len = 0;

		common->DPrintf( "Loading %s from journal file.\n", relativePath );
		if ( eventLoop->com_journalDataFile->Read( &len, sizeof( len ) )
			!= sizeof( len ) ) {
			return -1;
		}
		if ( len < 0 ) {
			common->FatalError( "journalDataFile is damaged" );
		}

		byte *buf = static_cast<byte *>( Mem_Alloc( len + 1 ) );
		if ( eventLoop->com_journalDataFile->Read( buf, len ) != len ) {
			common->FatalError( "Read from journalDataFile failed" );
		}

		// guarantee that it will have a trailing 0 for string operations
		buf[len] = 0;
		*buffer = buf;
		return len;
	}

	// look for it in the filesystem or pack files
	const std::unique_ptr<idFile> f(
		OpenFileRead( relativePath, ( buffer != nullptr ) ) );
	if ( !f ) {
		return -1;
	}

	const int len = f->Length();

	if ( timestamp ) {
		*timestamp = f->Timestamp();
	}

	if ( !buffer ) {
		return len;
	}

	byte     *buf = static_cast<byte *>( Mem_Alloc( len + 1 ) );
	const int read = f->Read( buf, len );

	// zeros in place of what a damaged file doesn't have, and always one at
	// the end for string operations
	memset( buf + read, 0, len + 1 - read );
	*buffer = buf;

	if ( journalLevel == 1 ) {
		common->DPrintf( "Writing %s to journal file.\n", relativePath );
		eventLoop->com_journalDataFile->Write( &len, sizeof( len ) );
		eventLoop->com_journalDataFile->Write( buf, len );
		eventLoop->com_journalDataFile->Flush();
	}

	return len;
}

/*
=============
idFileSystemLocal::FreeFile
=============
*/
void idFileSystemLocal::FreeFile( void *buffer ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}
	if ( !buffer ) {
		common->FatalError( "idFileSystemLocal::FreeFile( NULL )" );
	}
	Mem_Free( buffer );
}

/*
============
idFileSystemLocal::WriteFile

Filenames are relative to the search path
============
*/
int idFileSystemLocal::WriteFile( const char *relativePath, const void *buffer,
	int size, const char *basePath ) {
	idFile *f;

	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !relativePath || !buffer ) {
		common->FatalError( "idFileSystemLocal::WriteFile: NULL parameter" );
	}

	f = idFileSystemLocal::OpenFileWrite( relativePath, basePath );
	if ( !f ) {
		common->Printf( "Failed to open %s\n", relativePath );
		return -1;
	}

	size = f->Write( buffer, size );

	CloseFile( f );

	return size;
}

/*
=================
idFileSystemLocal::ParseAddonDef
=================
*/
std::unique_ptr<addonInfo_t> idFileSystemLocal::ParseAddonDef(
	const char *buf, int len ) {
	idLexer src;
	idToken token, token2;

	src.LoadMemory( buf, len, "<addon.conf>" );
	src.SetFlags( DECL_LEXER_FLAGS );
	if ( !src.SkipUntilString( "addonDef" ) ) {
		src.Warning( "ParseAddonDef: no addonDef" );
		return nullptr;
	}
	if ( !src.ReadToken( &token ) ) {
		src.Warning( "Expected {" );
		return nullptr;
	}

	auto info = std::make_unique<addonInfo_t>();

	// the checksums of the paks it needs
	while ( true ) {
		if ( !src.ReadToken( &token ) ) {
			return nullptr;
		}
		if ( !token.Icmp( "}" ) ) {
			break;
		}
		if ( token.type != TT_STRING ) {
			src.Warning(
				"Expected quoted string, but found '%s'", token.c_str() );
			return nullptr;
		}

		unsigned int checksum;
		if ( sscanf( token.c_str(), "0x%x", &checksum ) != 1
			&& sscanf( token.c_str(), "%x", &checksum ) != 1 ) {
			src.Warning( "Could not parse checksum '%s'", token.c_str() );
			return nullptr;
		}
		info->depends.Append( static_cast<int>( checksum ) );
	}

	// any number of mapDef entries
	while ( src.SkipUntilString( "mapDef" ) ) {
		if ( !src.ReadToken( &token ) ) {
			src.Warning( "Expected map path" );
			return nullptr;
		}

		idDict &dict = info->mapDecls.emplace_back();
		dict.Set( "path", token.c_str() );

		if ( !src.ReadToken( &token ) ) {
			src.Warning( "Expected {" );
			return nullptr;
		}

		while ( src.ReadToken( &token ) && token.Icmp( "}" ) ) {
			if ( token.type != TT_STRING ) {
				src.Warning(
					"Expected quoted string, but found '%s'", token.c_str() );
				return nullptr;
			}
			if ( !src.ReadToken( &token2 ) ) {
				src.Warning( "Unexpected end of file" );
				return nullptr;
			}

			if ( dict.FindKey( token ) ) {
				src.Warning( "'%s' already defined", token.c_str() );
			}
			dict.Set( token, token2 );
		}
	}
	return info;
}

/*
=================
idFileSystemLocal::LoadZipFile
=================
*/
std::unique_ptr<pack_t> idFileSystemLocal::LoadZipFile( const char *zipfile ) {
	struct stat info;
	if ( stat( zipfile, &info ) == -1 ) {
		return nullptr;
	}

	std::optional<std::vector<zipEntry_t>> entries =
		ReadZipDirectory( zipfile );
	if ( !entries ) {
		common->Warning( "%s is no pk4", zipfile );
		return nullptr;
	}

	auto pack = std::make_unique<pack_t>();
	pack->pakFilename = zipfile;
	pack->length = info.st_size;
	pack->files.reserve( entries->size() );

	// the pak is known by the checksums of all its files
	std::vector<int> crcs;

	for ( zipEntry_t &entry : *entries ) {
		if ( entry.size > 0 ) {
			crcs.push_back( LittleLong( static_cast<int>( entry.crc ) ) );
		}

		entry.name.ToLower();
		entry.name.BackSlashesToSlashes();

		fileInPack_t *&first = pack->hashTable[HashFileName( entry.name )];
		pack->files.push_back( { std::move( entry ), first } );
		first = &pack->files.back();
	}
	pack->checksum = LittleLong( static_cast<int>(
		MD4_BlockChecksum( crcs.data(), crcs.size() * sizeof( int ) ) ) );

	// check if this is an addon pak
	for ( const fileInPack_t *pakFile =
			  pack->hashTable[HashFileName( ADDON_CONFIG )];
		pakFile; pakFile = pakFile->next ) {
		if ( FilenameCompare( pakFile->entry.name, ADDON_CONFIG ) ) {
			continue;
		}
		pack->addon = true;

		// may be just an empty file if you don't bother about the mapDef
		const std::unique_ptr<idFile_InZip> file(
			ReadFileFromZip( *pack, *pakFile, ADDON_CONFIG ) );
		if ( file && file->Length() ) {
			std::vector<char> text( file->Length() + 1 );

			const int length = file->Read( text.data(), file->Length() );
			pack->addon_info = ParseAddonDef( text.data(), length );
		}
		break;
	}

	return pack;
}

/*
===============
idFileSystemLocal::AddZipFile
adds a downloaded pak file to the list so we can work out what we have and what
we still need the isNew flag is set to true, indicating that we cannot add this
pak to the search lists without a restart
===============
*/
int idFileSystemLocal::AddZipFile( const char *path ) {
	idStr fullpath = fs_savepath.GetString();

	fullpath.AppendPath( path );
	std::unique_ptr<pack_t> pak = LoadZipFile( fullpath );
	if ( !pak ) {
		common->Warning( "AddZipFile %s failed\n", path );
		return 0;
	}
	// insert the pak at the end of the search list - temporary until we restart
	pak->isNew = true;
	common->Printf( "Appended pk4 %s with checksum 0x%x\n",
		pak->pakFilename.c_str(), pak->checksum );

	const int checksum = pak->checksum;
	searchPaths.push_back( { std::move( pak ), nullptr } );
	return checksum;
}

/*
===============
idFileSystemLocal::AddUnique
===============
*/
int idFileSystemLocal::AddUnique(
	const char *name, idStrList &list, idHashIndex &hashIndex ) const {
	int i, hashKey;

	hashKey = hashIndex.GenerateKey( name );
	for ( i = hashIndex.First( hashKey ); i >= 0; i = hashIndex.Next( i ) ) {
		if ( list[i].Icmp( name ) == 0 ) {
			return i;
		}
	}
	i = list.Append( name );
	hashIndex.Add( hashKey, i );
	return i;
}

/*
===============
idFileSystemLocal::GetExtensionList
===============
*/
void idFileSystemLocal::GetExtensionList(
	const char *extension, idStrList &extensionList ) const {
	int s, e, l;

	l = idStr::Length( extension );
	s = 0;
	while ( true ) {
		e = idStr::FindChar( extension, '|', s, l );
		if ( e != -1 ) {
			extensionList.Append( idStr( extension, s, e ) );
			s = e + 1;
		} else {
			extensionList.Append( idStr( extension, s, l ) );
			break;
		}
	}
}

/*
===============
idFileSystemLocal::GetFileList

Does not clear the list first so this can be used to progressively build a file
list. When 'sort' is true only the new files added to the list are sorted.
===============
*/
int idFileSystemLocal::GetFileList( const char *relativePath,
	const idStrList &extensions, idStrList &list, idHashIndex &hashIndex,
	bool fullRelativePath, const char *gamedir ) {
	int   i, j;
	int   pathLength;
	idStr work;

	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !extensions.Num() ) {
		return 0;
	}

	if ( !relativePath || !IsSafePath( relativePath ) ) {
		return 0;
	}
	pathLength = strlen( relativePath );
	if ( pathLength ) {
		pathLength++; // for the trailing '/'
	}

	// search through the path, one element at a time, adding to list
	for ( const searchpath_t &search : searchPaths ) {
		if ( search.dir ) {
			if ( gamedir && strlen( gamedir ) ) {
				if ( search.dir->gamedir != gamedir ) {
					continue;
				}
			}

			idStrList sysFiles;
			idStr     netpath;

			netpath = BuildOSPath(
				search.dir->path, search.dir->gamedir, relativePath );

			for ( i = 0; i < extensions.Num(); i++ ) {
				// scan for files in the filesystem
				ListOSFiles( netpath, extensions[i], sysFiles );

				// if we are searching for directories, remove . and ..
				if ( extensions[i][0] == '/' && extensions[i][1] == 0 ) {
					sysFiles.Remove( "." );
					sysFiles.Remove( ".." );
				}

				for ( j = 0; j < sysFiles.Num(); j++ ) {
					// unique the match
					if ( fullRelativePath ) {
						work = relativePath;
						work += "/";
						work += sysFiles[j];
						AddUnique( work, list, hashIndex );
					} else {
						AddUnique( sysFiles[j], list, hashIndex );
					}
				}
			}
		} else if ( PackIsAllowed( *search.pack ) ) {
			// look through all the pak file elements
			for ( const fileInPack_t &file : search.pack->files ) {
				const char *name = file.entry.name;
				const int   length = file.entry.name.Length();

				// if the name is not long anough to at least contain the path
				if ( length <= pathLength ) {
					continue;
				}

				// check for a path match without the trailing '/'
				if ( pathLength
					&& idStr::Icmpn( name, relativePath, pathLength - 1 )
						!= 0 ) {
					continue;
				}

				// ensure we have a path, and not just a filename containing the
				// path
				if ( name[pathLength] == '\0' || name[pathLength - 1] != '/' ) {
					continue;
				}

				// make sure the file is not in a subdirectory
				for ( j = pathLength; name[j + 1] != '\0'; j++ ) {
					if ( name[j] == '/' ) {
						break;
					}
				}
				if ( name[j + 1] ) {
					continue;
				}

				// check for extension match
				for ( j = 0; j < extensions.Num(); j++ ) {
					if ( length >= extensions[j].Length()
						&& extensions[j].Icmp(
							   name + length - extensions[j].Length() )
							== 0 ) {
						break;
					}
				}
				if ( j >= extensions.Num() ) {
					continue;
				}

				// unique the match
				if ( fullRelativePath ) {
					work = relativePath;
					work += "/";
					work += name + pathLength;
					work.StripTrailing( '/' );
					AddUnique( work, list, hashIndex );
				} else {
					work = name + pathLength;
					work.StripTrailing( '/' );
					AddUnique( work, list, hashIndex );
				}
			}
		}
	}

	return list.Num();
}

/*
===============
idFileSystemLocal::ListFiles
===============
*/
idFileList *idFileSystemLocal::ListFiles( const char *relativePath,
	const char *extension, bool sort, bool fullRelativePath,
	const char *gamedir ) {
	idHashIndex hashIndex( 4096, 4096 );
	idStrList   extensionList;

	idFileList *fileList = new idFileList;
	fileList->basePath = relativePath;

	GetExtensionList( extension, extensionList );

	GetFileList( relativePath, extensionList, fileList->list, hashIndex,
		fullRelativePath, gamedir );

	if ( sort ) {
		idStrListSortPaths( fileList->list );
	}

	return fileList;
}

/*
===============
idFileSystemLocal::GetFileListTree
===============
*/
int idFileSystemLocal::GetFileListTree( const char *relativePath,
	const idStrList &extensions, idStrList &list, idHashIndex &hashIndex,
	const char *gamedir ) {
	int         i;
	idStrList   slash, folders( 128 );
	idHashIndex folderHashIndex( 1024, 128 );

	// recurse through the subdirectories
	slash.Append( "/" );
	GetFileList( relativePath, slash, folders, folderHashIndex, true, gamedir );
	for ( i = 0; i < folders.Num(); i++ ) {
		if ( folders[i][0] == '.' ) {
			continue;
		}
		if ( folders[i].Icmp( relativePath ) == 0 ) {
			continue;
		}
		GetFileListTree( folders[i], extensions, list, hashIndex, gamedir );
	}

	// list files in the current directory
	GetFileList( relativePath, extensions, list, hashIndex, true, gamedir );

	return list.Num();
}

/*
===============
idFileSystemLocal::ListFilesTree
===============
*/
idFileList *idFileSystemLocal::ListFilesTree( const char *relativePath,
	const char *extension, bool sort, const char *gamedir ) {
	idHashIndex hashIndex( 4096, 4096 );
	idStrList   extensionList;

	idFileList *fileList = new idFileList();
	fileList->basePath = relativePath;
	fileList->list.SetGranularity( 4096 );

	GetExtensionList( extension, extensionList );

	GetFileListTree(
		relativePath, extensionList, fileList->list, hashIndex, gamedir );

	if ( sort ) {
		idStrListSortPaths( fileList->list );
	}

	return fileList;
}

/*
===============
idFileSystemLocal::FreeFileList
===============
*/
void idFileSystemLocal::FreeFileList( idFileList *fileList ) {
	delete fileList;
}

/*
===============
idFileSystemLocal::ListMods
===============
*/
idModList *idFileSystemLocal::ListMods() {
	int       i;
	const int MAX_DESCRIPTION = 256;
	char      desc[MAX_DESCRIPTION];

	idStrList dirs;
	idStrList pk4s;

	idModList *list = new idModList;

	const char *search[4];
	int         isearch;

	search[0] = fs_savepath.GetString();
	search[1] = fs_devpath.GetString();
	search[2] = fs_basepath.GetString();
	search[3] = fs_cdpath.GetString();

	for ( isearch = 0; isearch < 4; isearch++ ) {
		dirs.Clear();
		pk4s.Clear();

		// scan for directories
		ListOSFiles( search[isearch], "/", dirs );

		dirs.Remove( "." );
		dirs.Remove( ".." );
		dirs.Remove( "base" );
		dirs.Remove( "pb" );

		// see if there are any pk4 files in each directory
		for ( i = 0; i < dirs.Num(); i++ ) {
			idStr gamepath = BuildOSPath( search[isearch], dirs[i], "" );
			ListOSFiles( gamepath, ".pk4", pk4s );
			if ( pk4s.Num() ) {
				if ( !list->mods.Find( dirs[i] ) ) {
					// D3 1.3 #31, only list d3xp if the pak is present
					if ( dirs[i].Icmp( "d3xp" ) || HasD3XP() ) {
						list->mods.Append( dirs[i] );
					}
				}
			}
		}
	}

	list->mods.Sort();

	// read the descriptions for each mod - search all paths
	for ( i = 0; i < list->mods.Num(); i++ ) {
		for ( isearch = 0; isearch < 4; isearch++ ) {
			idStr descfile = BuildOSPath(
				search[isearch], list->mods[i], "description.txt" );
			FILE *f = OpenOSFile( descfile, "r" );
			if ( f ) {
				if ( fgets( desc, MAX_DESCRIPTION, f ) ) {
					list->descriptions.Append( desc );
					fclose( f );
					break;
				} else {
					common->DWarning( "Error reading %s", descfile.c_str() );
					fclose( f );
					continue;
				}
			}
		}

		if ( isearch == 4 ) {
			list->descriptions.Append( list->mods[i] );
		}
	}

	list->mods.Insert( "" );
	list->descriptions.Insert( "Doom 3" );

	assert( list->mods.Num() == list->descriptions.Num() );

	return list;
}

/*
===============
idFileSystemLocal::FreeModList
===============
*/
void idFileSystemLocal::FreeModList( idModList *modList ) {
	delete modList;
}

/*
===============
idDEntry::Matches
===============
*/
bool idDEntry::Matches( const char *directory, const char *extension ) const {
	if ( !idDEntry::directory.Icmp( directory )
		&& !idDEntry::extension.Icmp( extension ) ) {
		return true;
	}
	return false;
}

/*
===============
idDEntry::Init
===============
*/
void idDEntry::Init(
	const char *directory, const char *extension, const idStrList &list ) {
	idDEntry::directory = directory;
	idDEntry::extension = extension;
	idStrList::operator=( list );
}

/*
===============
idDEntry::Clear
===============
*/
void idDEntry::Clear() {
	directory.Clear();
	extension.Clear();
	idStrList::Clear();
}

/*
===============
idFileSystemLocal::ListOSFiles

 call to the OS for a listing of files in an OS directory
 optionally, perform some caching of the entries
===============
*/
int idFileSystemLocal::ListOSFiles(
	const char *directory, const char *extension, idStrList &list ) {
	int i, j, ret;

	if ( !extension ) {
		extension = "";
	}

	if ( !fs_caseSensitiveOS.GetBool() ) {
		return Sys_ListFiles( directory, extension, list );
	}

	// try in cache
	i = dir_cache_index - 1;
	while ( i >= dir_cache_index - dir_cache_count ) {
		j = ( i + MAX_CACHED_DIRS ) % MAX_CACHED_DIRS;
		if ( dir_cache[j].Matches( directory, extension ) ) {
			list = dir_cache[j];
			return list.Num();
		}
		i--;
	}

	ret = Sys_ListFiles( directory, extension, list );

	if ( ret == -1 ) {
		return -1;
	}

	// push a new entry
	dir_cache[dir_cache_index].Init( directory, extension, list );
	dir_cache_index = ( dir_cache_index + 1 ) % MAX_CACHED_DIRS;
	if ( dir_cache_count < MAX_CACHED_DIRS ) {
		dir_cache_count++;
	}

	return ret;
}

/*
================
idFileSystemLocal::Dir_f
================
*/
void idFileSystemLocal::Dir_f( const idCmdArgs &args ) {
	idStr       relativePath;
	idStr       extension;
	idFileList *fileList;
	int         i;

	if ( args.Argc() < 2 || args.Argc() > 3 ) {
		common->Printf( "usage: dir <directory> [extension]\n" );
		return;
	}

	if ( args.Argc() == 2 ) {
		relativePath = args.Argv( 1 );
		extension = "";
	} else {
		relativePath = args.Argv( 1 );
		extension = args.Argv( 2 );
		if ( extension[0] != '.' ) {
			common->Warning( "extension should have a leading dot" );
		}
	}
	relativePath.BackSlashesToSlashes();
	relativePath.StripTrailing( '/' );

	common->Printf(
		"Listing of %s/*%s\n", relativePath.c_str(), extension.c_str() );
	common->Printf( "---------------\n" );

	fileList = fileSystemLocal.ListFiles( relativePath, extension );

	for ( i = 0; i < fileList->GetNumFiles(); i++ ) {
		common->Printf( "%s\n", fileList->GetFile( i ) );
	}
	common->Printf( "%d files\n", fileList->list.Num() );

	fileSystemLocal.FreeFileList( fileList );
}

/*
================
idFileSystemLocal::DirTree_f
================
*/
void idFileSystemLocal::DirTree_f( const idCmdArgs &args ) {
	idStr       relativePath;
	idStr       extension;
	idFileList *fileList;
	int         i;

	if ( args.Argc() < 2 || args.Argc() > 3 ) {
		common->Printf( "usage: dirtree <directory> [extension]\n" );
		return;
	}

	if ( args.Argc() == 2 ) {
		relativePath = args.Argv( 1 );
		extension = "";
	} else {
		relativePath = args.Argv( 1 );
		extension = args.Argv( 2 );
		if ( extension[0] != '.' ) {
			common->Warning( "extension should have a leading dot" );
		}
	}
	relativePath.BackSlashesToSlashes();
	relativePath.StripTrailing( '/' );

	common->Printf(
		"Listing of %s/*%s /s\n", relativePath.c_str(), extension.c_str() );
	common->Printf( "---------------\n" );

	fileList = fileSystemLocal.ListFilesTree( relativePath, extension );

	for ( i = 0; i < fileList->GetNumFiles(); i++ ) {
		common->Printf( "%s\n", fileList->GetFile( i ) );
	}
	common->Printf( "%d files\n", fileList->list.Num() );

	fileSystemLocal.FreeFileList( fileList );
}

/*
============
idFileSystemLocal::Path_f
============
*/
void idFileSystemLocal::Path_f( const idCmdArgs &args ) {
	common->Printf( "Current search path:\n" );
	for ( const searchpath_t &search : fileSystemLocal.searchPaths ) {
		if ( search.dir ) {
			common->Printf( "%s/%s\n", search.dir->path.c_str(),
				search.dir->gamedir.c_str() );
			continue;
		}

		const pack_t &pak = *search.pack;
		const int     numFiles = static_cast<int>( pak.files.size() );

		if ( com_developer.GetBool() ) {
			common->Printf( "%s (%i files - 0x%x %s%s)\n",
				pak.pakFilename.c_str(), numFiles, pak.checksum,
				pak.referenced ? "referenced" : "not referenced",
				pak.addon ? " - addon" : "" );
		} else {
			common->Printf(
				"%s (%i files)\n", pak.pakFilename.c_str(), numFiles );
		}

		if ( fileSystemLocal.serverPaks.Num() ) {
			common->Printf( fileSystemLocal.serverPaks.Find( search.pack.get() )
					? "    on the pure list\n"
					: "    not on the pure list\n" );
		}
	}

	// show addon packs that are *not* in the search lists
	common->Printf( "Addon pk4s:\n" );
	for ( const searchpath_t &search : fileSystemLocal.addonPaks ) {
		const pack_t &pak = *search.pack;
		const int     numFiles = static_cast<int>( pak.files.size() );

		if ( com_developer.GetBool() ) {
			common->Printf( "%s (%i files - 0x%x)\n", pak.pakFilename.c_str(),
				numFiles, pak.checksum );
		} else {
			common->Printf(
				"%s (%i files)\n", pak.pakFilename.c_str(), numFiles );
		}
	}
}

/*
============
idFileSystemLocal::TouchFile_f

The only purpose of this function is to allow game script files to copy
arbitrary files furing an "fs_copyfiles 1" run.
============
*/
void idFileSystemLocal::TouchFile_f( const idCmdArgs &args ) {
	idFile *f;

	if ( args.Argc() != 2 ) {
		common->Printf( "Usage: touchFile <file>\n" );
		return;
	}

	f = fileSystemLocal.OpenFileRead( args.Argv( 1 ) );
	if ( f ) {
		fileSystemLocal.CloseFile( f );
	}
}

/*
============
idFileSystemLocal::TouchFileList_f

Takes a text file and touches every file in it, use one file per line.
============
*/
void idFileSystemLocal::TouchFileList_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		common->Printf( "Usage: touchFileList <filename>\n" );
		return;
	}

	char *buffer;
	if ( fileSystem->ReadFile(
			 args.Argv( 1 ), reinterpret_cast<void **>( &buffer ), nullptr )
		< 0 ) {
		common->Printf( "Couldn't read %s\n", args.Argv( 1 ) );
		return;
	}

	idParser src( LEXFL_NOFATALERRORS | LEXFL_NOSTRINGCONCAT
		| LEXFL_ALLOWMULTICHARLITERALS | LEXFL_ALLOWBACKSLASHSTRINGCONCAT );
	src.LoadMemory( buffer, strlen( buffer ), args.Argv( 1 ) );

	idToken token;
	while ( src.IsLoaded() && src.ReadToken( &token ) ) {
		common->Printf( "%s\n", token.c_str() );
		session->UpdateScreen();

		idFile *f = fileSystemLocal.OpenFileRead( token );
		if ( f ) {
			fileSystemLocal.CloseFile( f );
		}
	}
	src.FreeSource();
	fileSystem->FreeFile( buffer );
}

/*
================
idFileSystemLocal::AddGameDirectory

Sets gameFolder, adds the directory to the head of the search paths, then loads
any pk4 files.
================
*/
void idFileSystemLocal::AddGameDirectory( const char *path, const char *dir ) {
	// check if the search path already exists
	for ( const searchpath_t &search : searchPaths ) {
		if ( search.dir && search.dir->path.Cmp( path ) == 0
			&& search.dir->gamedir.Cmp( dir ) == 0 ) {
			return;
		}
	}

	gameFolder = dir;

	auto directory = std::make_unique<directory_t>();
	directory->path = path;
	directory->gamedir = dir;
	searchPaths.insert(
		searchPaths.begin(), { nullptr, std::move( directory ) } );

	// find all pak files in this directory
	idStr pakfile = BuildOSPath( path, dir, "" );
	pakfile.StripTrailing( PATHSEPERATOR_CHAR );

	idStrList pakfiles;
	ListOSFiles( pakfile, ".pk4", pakfiles );

	// sort them so that later alphabetic matches override
	// earlier ones. This makes pak1.pk4 override pak0.pk4
	pakfiles.Sort();

	for ( int i = 0; i < pakfiles.Num(); i++ ) {
		pakfile = BuildOSPath( path, dir, pakfiles[i] );
		std::unique_ptr<pack_t> pak = LoadZipFile( pakfile );
		if ( !pak ) {
			continue;
		}
		common->Printf( "Loaded pk4 %s with checksum 0x%x\n", pakfile.c_str(),
			pak->checksum );

		// insert the pak after the directory it comes from
		searchPaths.insert(
			searchPaths.begin() + 1, { std::move( pak ), nullptr } );
	}
}

/*
================
idFileSystemLocal::SetupGameDirectories

  Takes care of the correct search order.
================
*/
void idFileSystemLocal::SetupGameDirectories( const char *gameName ) {
	// setup cdpath
	if ( fs_cdpath.GetString()[0] ) {
		AddGameDirectory( fs_cdpath.GetString(), gameName );
	}

	// setup basepath
	if ( fs_basepath.GetString()[0] ) {
		AddGameDirectory( fs_basepath.GetString(), gameName );
	}

	// setup devpath
	if ( fs_devpath.GetString()[0] ) {
		AddGameDirectory( fs_devpath.GetString(), gameName );
	}

	// setup savepath
	if ( fs_savepath.GetString()[0] ) {
		AddGameDirectory( fs_savepath.GetString(), gameName );
	}
}

/*
===============
idFileSystemLocal::FollowDependencies
===============
*/
void idFileSystemLocal::FollowAddonDependencies( pack_t *pak ) {
	assert( pak );
	if ( !pak->addon_info || !pak->addon_info->depends.Num() ) {
		return;
	}
	int i, num = pak->addon_info->depends.Num();
	for ( i = 0; i < num; i++ ) {
		pack_t *deppak =
			GetPackForChecksum( pak->addon_info->depends[i], true );
		if ( deppak ) {
			// make sure it hasn't been marked for search already
			if ( !deppak->addon_search ) {
				// must clean addonChecksums as we go
				int addon_index = addonChecksums.FindIndex( deppak->checksum );
				if ( addon_index >= 0 ) {
					addonChecksums.RemoveIndex( addon_index );
				}
				deppak->addon_search = true;
				common->Printf( "Addon pk4 %s 0x%x depends on pak %s 0x%x, "
								"will be searched\n",
					pak->pakFilename.c_str(), pak->checksum,
					deppak->pakFilename.c_str(), deppak->checksum );
				FollowAddonDependencies( deppak );
			}
		} else {
			common->Printf( "Addon pk4 %s 0x%x depends on unknown pak 0x%x\n",
				pak->pakFilename.c_str(), pak->checksum,
				pak->addon_info->depends[i] );
		}
	}
}

/*
================
idFileSystemLocal::SelectAddons

All addon paks are in the search list at first. Keep those that are asked for
and what they depend on, the others go to a list of their own
================
*/
void idFileSystemLocal::SelectAddons() {
	for ( const searchpath_t &search : searchPaths ) {
		pack_t *pak = search.pack.get();

		if ( !pak || !pak->addon ) {
			continue;
		}
		if ( fs_searchAddons.GetBool() ) {
			// when we have fs_searchAddons on we should never have
			// addonChecksums
			assert( !addonChecksums.Num() );
			pak->addon_search = true;
			continue;
		}

		const int addonIndex = addonChecksums.FindIndex( pak->checksum );
		if ( addonIndex >= 0 ) {
			// any pak getting flagged as addon_search should also have been
			// removed from addonChecksums already
			assert( !pak->addon_search );
			pak->addon_search = true;
			addonChecksums.RemoveIndex( addonIndex );
			FollowAddonDependencies( pak );
		}
	}

	for ( auto search = searchPaths.begin(); search != searchPaths.end(); ) {
		const pack_t *pak = search->pack.get();

		if ( !pak || !pak->addon ) {
			++search;
			continue;
		}

		common->Printf( "Addon pk4 %s with checksum 0x%x is on %s list\n",
			pak->pakFilename.c_str(), pak->checksum,
			pak->addon_search ? "the search" : "addon" );

		if ( pak->addon_search ) {
			++search;
		} else {
			addonPaks.insert( addonPaks.begin(), std::move( *search ) );
			search = searchPaths.erase( search );
		}
	}

	// all addon paks found and accounted for
	assert( !addonChecksums.Num() );

	// just in case
	addonChecksums.Clear();
}

/*
================
idFileSystemLocal::FailPureRestart
================
*/
void idFileSystemLocal::FailPureRestart() {
	if ( fs_debug.GetBool() ) {
		idStr checks;
		for ( int i = 0; i < serverPaks.Num(); i++ ) {
			checks += va( "%x ", serverPaks[i]->checksum );
		}
		common->Printf(
			"%d pure paks - %s\n", serverPaks.Num(), checks.c_str() );

		checks.Clear();
		for ( int i = 0; i < restartChecksums.Num(); i++ ) {
			checks += va( "%x ", restartChecksums[i] );
		}
		common->Printf(
			"%d paks left - %s\n", restartChecksums.Num(), checks.c_str() );
	}
	common->FatalError(
		"Failed to restart with pure mode restrictions for server connect" );
}

/*
================
idFileSystemLocal::OrderPurePaks

Search the paks of a pure server in the order it has. SetRestartChecksums() saw
all of them once
================
*/
void idFileSystemLocal::OrderPurePaks() {
	size_t i = 0;

	while ( restartChecksums.Num() ) {
		if ( i == searchPaths.size() ) {
			FailPureRestart();
		}

		pack_t   *pak = searchPaths[i].pack.get();
		const int order =
			pak ? restartChecksums.FindIndex( pak->checksum ) : -1;

		if ( order > 0 ) {
			// it comes later, the last of the list can't
			if ( i + 1 == searchPaths.size() ) {
				FailPureRestart();
			}
			std::rotate( searchPaths.begin() + i, searchPaths.begin() + i + 1,
				searchPaths.end() );
			continue;
		}

		if ( order == 0 ) {
			// this pak is the next one in the pure search order
			serverPaks.Append( pak );
			restartChecksums.RemoveIndex( 0 );
		}
		i++;
	}
}

/*
================
idFileSystemLocal::Startup
================
*/
void idFileSystemLocal::Startup() {
	common->Printf( "------ Initializing File System ------\n" );

	if ( restartChecksums.Num() ) {
		common->Printf( "restarting in pure mode with %d pak files\n",
			restartChecksums.Num() );
	}
	if ( addonChecksums.Num() ) {
		common->Printf(
			"restarting filesystem with %d addon pak file(s) to include\n",
			addonChecksums.Num() );
	}

	SetupGameDirectories( BASE_GAMEDIR );

	// fs_game_base override
	if ( fs_game_base.GetString()[0]
		&& idStr::Icmp( fs_game_base.GetString(), BASE_GAMEDIR ) ) {
		SetupGameDirectories( fs_game_base.GetString() );
	}

	// fs_game override
	if ( fs_game.GetString()[0]
		&& idStr::Icmp( fs_game.GetString(), BASE_GAMEDIR )
		&& idStr::Icmp( fs_game.GetString(), fs_game_base.GetString() ) ) {
		SetupGameDirectories( fs_game.GetString() );
	}

	SelectAddons();
	OrderPurePaks();

	// add our commands
	cmdSystem->AddCommand( "dir", Dir_f, CMD_FL_SYSTEM, "lists a folder",
		idCmdSystem::ArgCompletion_FileName );
	cmdSystem->AddCommand(
		"dirtree", DirTree_f, CMD_FL_SYSTEM, "lists a folder with subfolders" );
	cmdSystem->AddCommand(
		"path", Path_f, CMD_FL_SYSTEM, "lists search paths" );
	cmdSystem->AddCommand(
		"touchFile", TouchFile_f, CMD_FL_SYSTEM, "touches a file" );
	cmdSystem->AddCommand( "touchFileList", TouchFileList_f, CMD_FL_SYSTEM,
		"touches a list of files" );

	// print the current search paths
	Path_f( idCmdArgs() );

	common->Printf( "file system initialized.\n" );
	common->Printf( "--------------------------------------\n" );
}

/*
=====================
idFileSystemLocal::UpdatePureServerChecksums
=====================
*/
void idFileSystemLocal::UpdatePureServerChecksums() {
	serverPaks.Clear();
	for ( const searchpath_t &search : searchPaths ) {
		pack_t *pak = search.pack.get();
		if ( !pak ) {
			continue;
		}

		const pureStatus_t status = GetPackStatus( pak );
		if ( status == PURE_NEVER
			|| ( status == PURE_NEUTRAL && !pak->referenced ) ) {
			continue;
		}

		serverPaks.Append( pak );
		if ( serverPaks.Num() >= MAX_PURE_PAKS ) {
			common->FatalError(
				"MAX_PURE_PAKS ( %d ) exceeded\n", MAX_PURE_PAKS );
		}
	}

	if ( fs_debug.GetBool() ) {
		idStr checks;
		for ( int i = 0; i < serverPaks.Num(); i++ ) {
			checks += va( "%x ", serverPaks[i]->checksum );
		}
		common->Printf( "set pure list - %d paks ( %s)\n", serverPaks.Num(),
			checks.c_str() );
	}
}

/*
=====================
idFileSystemLocal::GetPackForChecksum
=====================
*/
pack_t *idFileSystemLocal::GetPackForChecksum(
	int checksum, bool searchAddons ) {
	for ( const searchpath_t &search : searchPaths ) {
		if ( search.pack && search.pack->checksum == checksum ) {
			return search.pack.get();
		}
	}
	if ( searchAddons ) {
		for ( const searchpath_t &search : addonPaks ) {
			assert( search.pack && search.pack->addon );
			if ( search.pack->checksum == checksum ) {
				return search.pack.get();
			}
		}
	}
	return nullptr;
}

/*
===============
idFileSystemLocal::ValidateDownloadPakForChecksum
===============
*/
int idFileSystemLocal::ValidateDownloadPakForChecksum(
	int checksum, char path[MAX_STRING_CHARS] ) {
	int       i;
	idStrList testList;
	idStr     name;
	idStr     relativePath;
	pack_t   *pak = GetPackForChecksum( checksum );

	if ( !pak ) {
		return 0;
	}

	// validate this pak for a potential download
	// ignore pak*.pk4 for download. those are reserved to distribution and
	// cannot be downloaded
	name = pak->pakFilename;
	name.StripPath();
	if ( strstr( name.c_str(), "pak" ) == name.c_str() ) {
		common->DPrintf(
			"%s is not a donwloadable pak\n", pak->pakFilename.c_str() );
		return 0;
	}

	// extract a path that includes the fs_game: != OSPathToRelativePath
	testList.Append( fs_savepath.GetString() );
	testList.Append( fs_devpath.GetString() );
	testList.Append( fs_basepath.GetString() );
	testList.Append( fs_cdpath.GetString() );
	for ( i = 0; i < testList.Num(); i++ ) {
		if ( testList[i].Length()
			&& !testList[i].Icmpn( pak->pakFilename, testList[i].Length() ) ) {
			relativePath = pak->pakFilename.c_str() + testList[i].Length() + 1;
			break;
		}
	}
	if ( i == testList.Num() ) {
		common->Warning( "idFileSystem::ValidateDownloadPak: failed to extract "
						 "relative path for %s",
			pak->pakFilename.c_str() );
		return 0;
	}
	if ( pak->length > INT_MAX ) {
		common->Warning(
			"%s is too big for a download", pak->pakFilename.c_str() );
		return 0;
	}

	idStr::Copynz( path, relativePath, MAX_STRING_CHARS );
	return static_cast<int>( pak->length );
}

/*
=====================
idFileSystemLocal::ClearPureChecksums
=====================
*/
void idFileSystemLocal::ClearPureChecksums() {
	common->DPrintf( "Cleared pure server lock\n" );
	serverPaks.Clear();
}

/*
=====================
idFileSystemLocal::SetPureServerChecksums
set the pure paks according to what the server asks
if that's not possible, identify why and build an answer
can be:
  loadedFileFromDir - some files were loaded from directories instead of
    paks (a restart in pure pak-only is required)
  missing/wrong checksums - some pak files would need to be installed/updated
    (downloaded for instance), some pak files currently referenced are not
    referenced by the server
  wrong order - if the pak order doesn't match, means some stuff could have
    been loaded from somewhere else
server referenced files are prepended to the list if possible ( that doesn't
break pureness )
=====================
*/
fsPureReply_t idFileSystemLocal::SetPureServerChecksums(
	const int pureChecksums[MAX_PURE_PAKS],
	int       missingChecksums[MAX_PURE_PAKS] ) {
	pack_t *pack;
	int     i, j, imissing;
	bool    success = true;
	bool    canPrepend = true;

	imissing = 0;
	missingChecksums[0] = 0;

	if ( pureChecksums[0] == 0 ) {
		ClearPureChecksums();
		return PURE_OK;
	}

	if ( !serverPaks.Num() ) {
		// there was no pure lockdown yet - lock to what we already have
		UpdatePureServerChecksums();
	}
	i = 0;
	j = 0;
	while ( pureChecksums[i] ) {
		if ( j < serverPaks.Num()
			&& serverPaks[j]->checksum == pureChecksums[i] ) {
			// once you start matching into the list there is no prepending
			// anymore
			canPrepend = false;
			i++;
			j++; // the pak is matched, is in the right order, continue..
		} else {
			pack = GetPackForChecksum( pureChecksums[i], true );
			if ( pack && pack->addon && !pack->addon_search ) {
				// this is an addon pack, and it's not on our current search
				// list setting success to false meaning that a restart
				// including this addon is required
				if ( fs_debug.GetBool() ) {
					common->Printf( "pak %s checksumed 0x%x is on addon list. "
									"Restart required.\n",
						pack->pakFilename.c_str(), pack->checksum );
				}
				success = false;
			}
			if ( pack && pack->isNew ) {
				// that's a downloaded pack, we will need to restart
				if ( fs_debug.GetBool() ) {
					common->Printf( "pak %s checksumed 0x%x is a newly "
									"downloaded file. Restart required.\n",
						pack->pakFilename.c_str(), pack->checksum );
				}
				success = false;
			}
			if ( pack ) {
				if ( canPrepend ) {
					// we still have a chance
					if ( fs_debug.GetBool() ) {
						common->Printf(
							"prepend pak %s checksumed 0x%x at index %d\n",
							pack->pakFilename.c_str(), pack->checksum, j );
					}
					// NOTE: there is a light possibility this adds at the end
					// of the list if UpdatePureServerChecksums didn't set
					// anything
					serverPaks.Insert( pack, j );
					i++;
					j++; // continue..
				} else {
					success = false;
					if ( fs_debug.GetBool() ) {
						// verbose the situation
						if ( serverPaks.Find( pack ) ) {
							common->Printf( "pak %s checksumed 0x%x is in the "
											"pure list at wrong index. Current "
											"index is %d, found at %d\n",
								pack->pakFilename.c_str(), pack->checksum, j,
								serverPaks.FindIndex( pack ) );
						} else {
							common->Printf(
								"pak %s checksumed 0x%x can't be added to pure "
								"list because of search order\n",
								pack->pakFilename.c_str(), pack->checksum );
						}
					}
					i++; // advance server checksums only
				}
			} else {
				// didn't find a matching checksum
				success = false;
				missingChecksums[imissing++] = pureChecksums[i];
				missingChecksums[imissing] = 0;
				if ( fs_debug.GetBool() ) {
					common->Printf(
						"checksum not found - 0x%x\n", pureChecksums[i] );
				}
				i++; // advance the server checksums only
			}
		}
	}
	while ( j < serverPaks.Num() ) {
		// just in case some extra pak files are referenced at the end of our
		// local list
		success = false;
		if ( fs_debug.GetBool() ) {
			common->Printf( "pak %s checksumed 0x%x is an extra reference at "
							"the end of local pure list\n",
				serverPaks[j]->pakFilename.c_str(), serverPaks[j]->checksum );
		}
		j++;
	}

	if ( imissing ) {
		return PURE_MISSING;
	}

	// one last check
	if ( loadedFileFromDir ) {
		success = false;
		if ( fs_debug.GetBool() ) {
			common->Printf(
				"SetPureServerChecksums: there are files loaded from dir\n" );
		}
	}
	return ( success ? PURE_OK : PURE_RESTART );
}

/*
=====================
idFileSystemLocal::GetPureServerChecksums
=====================
*/
void idFileSystemLocal::GetPureServerChecksums( int checksums[MAX_PURE_PAKS] ) {
	// what a server put in front may have made the list longer
	const int num = std::min( serverPaks.Num(), MAX_PURE_PAKS - 1 );

	for ( int i = 0; i < num; i++ ) {
		checksums[i] = serverPaks[i]->checksum;
	}
	checksums[num] = 0;
}

/*
=====================
idFileSystemLocal::SetRestartChecksums
=====================
*/
void idFileSystemLocal::SetRestartChecksums(
	const int pureChecksums[MAX_PURE_PAKS] ) {
	int     i;
	pack_t *pack;

	restartChecksums.Clear();
	i = 0;
	while ( pureChecksums[i] ) {
		pack = GetPackForChecksum( pureChecksums[i], true );
		if ( !pack ) {
			common->FatalError(
				"SetRestartChecksums failed: no pak for checksum 0x%x\n",
				pureChecksums[i] );
		}
		if ( pack->addon && addonChecksums.FindIndex( pack->checksum ) < 0 ) {
			// can't mark it pure if we're not even gonna search it :-)
			addonChecksums.Append( pack->checksum );
		}
		// the server decides what is in the list, twice makes no sense
		restartChecksums.AddUnique( pureChecksums[i] );
		i++;
	}
}

/*
================
idFileSystemLocal::SelectDemo

run the demo when it's the only game data there is
================
*/
void idFileSystemLocal::SelectDemo() {
	idStrList paks;

	if ( fs_game.GetString()[0] || fs_game_base.GetString()[0] ) {
		return;
	}

	if ( ListOSFiles( BuildOSPath( fs_basepath.GetString(), BASE_GAMEDIR, "" ),
			 ".pk4", paks )
		> 0 ) {
		return;
	}

	if ( ListOSFiles( BuildOSPath( fs_basepath.GetString(), DEMO_GAMEDIR, "" ),
			 ".pk4", paks )
		> 0 ) {
		common->Printf( "no full game found, running the demo\n" );
		fs_game.SetString( DEMO_GAMEDIR );
	}
}

/*
================
idFileSystemLocal::Init

Called only at inital startup, not when the filesystem
is resetting due to a game change
================
*/
void idFileSystemLocal::Init() {
	// allow command line parms to override our defaults
	// we have to specially handle this, because normal command
	// line variable sets don't happen until after the filesystem
	// has already been initialized
	common->StartupVariable( "fs_basepath", false );
	common->StartupVariable( "fs_savepath", false );
	common->StartupVariable( "fs_cdpath", false );
	common->StartupVariable( "fs_devpath", false );
	common->StartupVariable( "fs_game", false );
	common->StartupVariable( "fs_game_base", false );
	common->StartupVariable( "fs_copyfiles", false );
	common->StartupVariable( "fs_restrict", false );
	common->StartupVariable( "fs_searchAddons", false );

	if ( fs_basepath.GetString()[0] == '\0' ) {
		fs_basepath.SetString( Sys_DefaultBasePath() );
	}
	if ( fs_savepath.GetString()[0] == '\0' ) {
		fs_savepath.SetString( Sys_DefaultSavePath() );
	}
	if ( fs_cdpath.GetString()[0] == '\0' ) {
		fs_cdpath.SetString( Sys_DefaultCDPath() );
	}

	if ( fs_devpath.GetString()[0] == '\0' ) {
		fs_devpath.SetString( fs_savepath.GetString() );
	}

	SelectDemo();

	// try to start up normally
	Startup();

	// spawn a thread to handle background file reads
	StartBackgroundDownloadThread();

	// if we can't find default.cfg, assume that the paths are
	// busted and error out now, rather than getting an unreadable
	// graphics screen when the font fails to load
	// Dedicated servers can run with no outside files at all
	if ( ReadFile( "default.cfg", nullptr, nullptr ) <= 0 ) {
		common->FatalError( "Couldn't load default.cfg" );
	}
}

/*
================
idFileSystemLocal::Restart
================
*/
void idFileSystemLocal::Restart() {
	// free anything we currently have loaded
	Shutdown( true );

	Startup();

	// if we can't find default.cfg, assume that the paths are
	// busted and error out now, rather than getting an unreadable
	// graphics screen when the font fails to load
	if ( ReadFile( "default.cfg", nullptr, nullptr ) <= 0 ) {
		common->FatalError( "Couldn't load default.cfg" );
	}
}

/*
================
idFileSystemLocal::Shutdown

Frees all resources and closes all files
================
*/
void idFileSystemLocal::Shutdown( bool reloading ) {
	gameFolder.Clear();

	serverPaks.Clear();
	if ( !reloading ) {
		restartChecksums.Clear();
		addonChecksums.Clear();
	}
	loadedFileFromDir = false;

	ClearDirCache();

	// any FS_ calls will now be an error until reinitialized
	searchPaths.clear();
	addonPaks.clear();

	cmdSystem->RemoveCommand( "path" );
	cmdSystem->RemoveCommand( "dir" );
	cmdSystem->RemoveCommand( "dirtree" );
	cmdSystem->RemoveCommand( "touchFile" );
	cmdSystem->RemoveCommand( "touchFileList" );

	mapDict.Clear();
}

/*
================
idFileSystemLocal::IsInitialized
================
*/
bool idFileSystemLocal::IsInitialized() const {
	return !searchPaths.empty();
}

/*
==============================================================================

Opening files

==============================================================================
*/

/*
===========
idFileSystemLocal::FileAllowedFromDir
===========
*/
bool idFileSystemLocal::FileAllowedFromDir( const char *path ) {
	const std::string_view name = path;

	// configuration, journals, and scripts such as the map cycle
	for ( const char *extension : { ".cfg", ".dat", ".scriptcfg" } ) {
		if ( name.ends_with( extension ) ) {
			return true;
		}
	}

	// dynamic modules are handled a different way for pure
	for ( const char *extension : { ".dll", ".so", ".dylib" } ) {
		if ( name.ends_with( extension ) ) {
			return true;
		}
	}

	// note: cd and xp keys, as well as config.spec are opened through an
	// explicit OS path and don't hit this

	if ( name.starts_with( "savegames" ) ) {
		return name.ends_with( ".tga" ) || name.ends_with( ".txt" )
			|| name.ends_with( ".save" );
	}

	// screen shots, objectives, splash screens extracted from addons
	for ( const char *directory :
		{ "screenshots", "maps/game", "guis/assets/splash/addon" } ) {
		if ( name.starts_with( directory ) ) {
			return name.ends_with( ".tga" );
		}
	}

	return false;
}

/*
===========
idFileSystemLocal::GetPackStatus
===========
*/
pureStatus_t idFileSystemLocal::GetPackStatus( pack_t *pak ) {
	if ( pak->pureStatus != PURE_UNKNOWN ) {
		return pak->pureStatus;
	}

	const auto isExcluded = []( const fileInPack_t &file ) {
		const idStr &name = file.entry.name;

		for ( int i = 0; pureExclusions[i].func != nullptr; i++ ) {
			if ( pureExclusions[i].func(
					 pureExclusions[i], name.Length(), name ) ) {
				return true;
			}
		}
		return false;
	};

	const auto candidate = std::ranges::find_if_not( pak->files, isExcluded );
	if ( candidate == pak->files.end() ) {
		pak->pureStatus = PURE_NEVER;
		return PURE_NEVER;
	}
	common->DPrintf( "pak '%s' candidate for pure: '%s'\n",
		pak->pakFilename.c_str(), candidate->entry.name.c_str() );

	// paks of the distribution
	idStr name;
	pak->pakFilename.ExtractFileName( name );
	pak->pureStatus =
		name.IcmpPrefixPath( "pak" ) == 0 ? PURE_ALWAYS : PURE_NEUTRAL;
	return pak->pureStatus;
}

/*
===========
idFileSystemLocal::ReadFileFromZip

Returns null if the pak is damaged there
===========
*/
idFile_InZip *idFileSystemLocal::ReadFileFromZip(
	const pack_t &pak, const fileInPack_t &pakFile, const char *relativePath ) {
	std::unique_ptr<idZipStream> stream =
		idZipStream::Open( pak.pakFilename, pakFile.entry );
	if ( !stream ) {
		return nullptr;
	}

	const idStr fullPath = pak.pakFilename + "/" + relativePath;
	return new idFile_InZip( relativePath, fullPath,
		static_cast<int>( pakFile.entry.size ), std::move( stream ) );
}

/*
===========
idFileSystemLocal::CopyFoundFile

What fs_copyfiles asks for, now that a file was found in this directory
===========
*/
void idFileSystemLocal::CopyFoundFile(
	const char *OSPath, const char *relativePath, const directory_t &dir ) {
	idStr copypath =
		BuildOSPath( fs_savepath.GetString(), dir.gamedir, relativePath );
	idStr name = OSPath;

	// with the case that the file has on disk
	name.StripPath();
	copypath.StripFilename();
	copypath += PATHSEPERATOR_STR;
	copypath += name;

	const bool isFromCDPath = !dir.path.Cmp( fs_cdpath.GetString() );
	const bool isFromSavePath = !dir.path.Cmp( fs_savepath.GetString() );
	const bool isFromBasePath = !dir.path.Cmp( fs_basepath.GetString() );

	switch ( fs_copyfiles.GetInteger() ) {
		case 1:
			// copy from cd path only
			if ( isFromCDPath ) {
				CopyFile( OSPath, copypath );
			}
			break;
		case 2:
			// from cd path + timestamps
			if ( isFromCDPath ) {
				CopyFile( OSPath, copypath );
			} else if ( isFromSavePath || isFromBasePath ) {
				const idStr sourcepath = BuildOSPath(
					fs_cdpath.GetString(), dir.gamedir, relativePath );
				const filePtr_t source( OpenOSFile( sourcepath, "r" ) );
				const filePtr_t copy( OpenOSFile( copypath, "r" ) );

				if ( source && copy
					&& Sys_FileTimeStamp( source.get() )
						> Sys_FileTimeStamp( copy.get() ) ) {
					CopyFile( sourcepath, copypath );
				}
			}
			break;
		case 3:
			if ( isFromCDPath || isFromBasePath ) {
				CopyFile( OSPath, copypath );
			}
			break;
		case 4:
			if ( isFromCDPath && !isFromBasePath ) {
				CopyFile( OSPath, copypath );
			}
			break;
	}
}

/*
===========
idFileSystemLocal::OpenFromDirectory
===========
*/
idFile *idFileSystemLocal::OpenFromDirectory(
	const directory_t &dir, const char *relativePath, bool allowCopyFiles ) {
	idStr netpath = BuildOSPath( dir.path, dir.gamedir, relativePath );
	FILE *fp = OpenOSFileCorrectName( netpath, "rb" );
	if ( !fp ) {
		return nullptr;
	}

	auto file = std::make_unique<idFile_Permanent>();
	file->o = fp;
	file->name = relativePath;
	file->fullPath = netpath;
	file->mode = ( 1 << FS_READ );
	file->fileSize = OSFileLength( fp, netpath );
	if ( file->fileSize < 0 ) {
		return nullptr;
	}

	if ( fs_debug.GetInteger() ) {
		common->Printf( "idFileSystem::OpenFileRead: %s (found in '%s/%s')\n",
			relativePath, dir.path.c_str(), dir.gamedir.c_str() );
	}

	if ( !loadedFileFromDir && !FileAllowedFromDir( relativePath ) ) {
		if ( restartChecksums.Num() ) {
			common->FatalError( "'%s' loaded from directory: Failed to restart "
								"with pure mode restrictions for server "
								"connect",
				relativePath );
		}
		common->DPrintf( "filesystem: switching to pure mode will require a "
						 "restart. '%s' loaded from directory.\n",
			relativePath );
		loadedFileFromDir = true;
	}

	if ( allowCopyFiles && fs_copyfiles.GetInteger() ) {
		CopyFoundFile( netpath, relativePath, dir );
	}
	return file.release();
}

/*
===========
idFileSystemLocal::OpenFromPack
===========
*/
idFile *idFileSystemLocal::OpenFromPack(
	const pack_t &pak, const char *relativePath ) {
	for ( const fileInPack_t *pakFile =
			  pak.hashTable[HashFileName( relativePath )];
		pakFile; pakFile = pakFile->next ) {
		// case and separator insensitive comparisons
		if ( !FilenameCompare( pakFile->entry.name, relativePath ) ) {
			return ReadFileFromZip( pak, *pakFile, relativePath );
		}
	}
	return nullptr;
}

/*
===========
idFileSystemLocal::OpenFileReadFlags

Finds the file in the search path, following search flag recommendations. It is
either a separate file or one in a ZIP file, foundInPak tells which.
===========
*/
idFile *idFileSystemLocal::OpenFileReadFlags( const char *relativePath,
	int searchFlags, pack_t **foundInPak, bool allowCopyFiles,
	const char *gamedir ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !relativePath ) {
		common->FatalError( "idFileSystemLocal::OpenFileRead: NULL "
							"'relativePath' parameter passed\n" );
	}

	if ( foundInPak ) {
		*foundInPak = nullptr;
	}

	relativePath = SkipLeadingSlash( relativePath );
	if ( !relativePath[0] || !IsSafePath( relativePath ) ) {
		return nullptr;
	}

	// make sure the doomkey file is only readable by game at initialization
	// any other time the key should only be accessed in memory using the
	// provided functions
	if ( common->IsInitialized()
		&& ( idStr::Icmp( relativePath, CDKEY_FILE ) == 0
			|| idStr::Icmp( relativePath, XPKEY_FILE ) == 0 ) ) {
		return nullptr;
	}

	// a restricted or pure game takes only .cfg files and the like from
	// directories
	const bool searchDirs = ( searchFlags & FSFLAG_SEARCH_DIRS )
		&& ( ( !fs_restrict.GetBool() && !serverPaks.Num() )
			|| FileAllowedFromDir( relativePath ) );
	const bool searchPaks = searchFlags & FSFLAG_SEARCH_PAKS;

	//
	// search through the path, one element at a time
	//

	for ( const searchpath_t &search : searchPaths ) {
		if ( search.dir ) {
			if ( !searchDirs
				|| ( gamedir && gamedir[0]
					&& search.dir->gamedir != gamedir ) ) {
				continue;
			}

			idFile *file =
				OpenFromDirectory( *search.dir, relativePath, allowCopyFiles );
			if ( file ) {
				return file;
			}
			continue;
		}

		pack_t &pak = *search.pack;
		if ( !searchPaks || !PackIsAllowed( pak ) ) {
			continue;
		}

		idFile *file = OpenFromPack( pak, relativePath );
		if ( !file ) {
			continue;
		}

		if ( foundInPak ) {
			*foundInPak = &pak;
		}
		if ( fs_debug.GetInteger() ) {
			common->Printf(
				"idFileSystem::OpenFileRead: %s (found in '%s'%s)\n",
				relativePath, pak.pakFilename.c_str(),
				pak.referenced ? "" : ", now referenced" );
		}
		pak.referenced = true;
		return file;
	}

	if ( searchFlags & FSFLAG_SEARCH_ADDONS ) {
		for ( const searchpath_t &search : addonPaks ) {
			idFile *file = OpenFromPack( *search.pack, relativePath );
			if ( !file ) {
				continue;
			}

			// we don't toggle pure on paks found in addons - they can't be
			// used without a reloadEngine anyway
			if ( foundInPak ) {
				*foundInPak = search.pack.get();
			}
			if ( fs_debug.GetInteger() ) {
				common->Printf( "idFileSystem::OpenFileRead: %s (found in "
								"addon pk4 '%s')\n",
					relativePath, search.pack->pakFilename.c_str() );
			}
			return file;
		}
	}

	if ( fs_debug.GetInteger() ) {
		common->Printf( "Can't find %s\n", relativePath );
	}

	return nullptr;
}

/*
===========
idFileSystemLocal::OpenFileRead
===========
*/
idFile *idFileSystemLocal::OpenFileRead(
	const char *relativePath, bool allowCopyFiles, const char *gamedir ) {
	return OpenFileReadFlags( relativePath,
		FSFLAG_SEARCH_DIRS | FSFLAG_SEARCH_PAKS, nullptr, allowCopyFiles,
		gamedir );
}

/*
===========
idFileSystemLocal::OpenForWriting

Creates the directories for it, basePath is the cvar with the path they are in
===========
*/
idFile_Permanent *idFileSystemLocal::OpenForWriting( const char *relativePath,
	const char *basePath, const char *openMode, int mode ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	if ( !IsSafePath( relativePath ) ) {
		common->Warning( "refusing to write '%s'", relativePath );
		return nullptr;
	}

	const idStr OSPath = RelativePathToOSPath( relativePath, basePath );

	// if the dir we are writing to is in our current list, it will be outdated
	// so just flush everything
	ClearDirCache();

	common->DPrintf( "writing to: %s\n", OSPath.c_str() );
	CreateOSPath( OSPath );

	return OpenPermanentFile( relativePath, OSPath, openMode, mode ).release();
}

/*
===========
idFileSystemLocal::OpenFileWrite
===========
*/
idFile *idFileSystemLocal::OpenFileWrite(
	const char *relativePath, const char *basePath ) {
	return OpenForWriting( relativePath, basePath, "wb", 1 << FS_WRITE );
}

/*
===========
idFileSystemLocal::OpenExplicitFileRead
===========
*/
idFile *idFileSystemLocal::OpenExplicitFileRead( const char *OSPath ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	common->DPrintf(
		"idFileSystem::OpenExplicitFileRead - reading from: %s\n", OSPath );

	return OpenPermanentFile( OSPath, OSPath, "rb", 1 << FS_READ ).release();
}

/*
===========
idFileSystemLocal::OpenExplicitFileWrite
===========
*/
idFile *idFileSystemLocal::OpenExplicitFileWrite( const char *OSPath ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}

	common->DPrintf( "writing to: %s\n", OSPath );
	CreateOSPath( OSPath );

	return OpenPermanentFile( OSPath, OSPath, "wb", 1 << FS_WRITE ).release();
}

/*
===========
idFileSystemLocal::OpenFileAppend
===========
*/
idFile *idFileSystemLocal::OpenFileAppend(
	const char *relativePath, bool sync, const char *basePath ) {
	idFile_Permanent *file = OpenForWriting(
		relativePath, basePath, "ab", ( 1 << FS_WRITE ) + ( 1 << FS_APPEND ) );

	if ( file ) {
		file->handleSync = sync;
	}
	return file;
}

/*
================
idFileSystemLocal::OpenFileByMode
================
*/
idFile *idFileSystemLocal::OpenFileByMode(
	const char *relativePath, fsMode_t mode ) {
	if ( mode == FS_READ ) {
		return OpenFileRead( relativePath );
	}
	if ( mode == FS_WRITE ) {
		return OpenFileWrite( relativePath );
	}
	if ( mode == FS_APPEND ) {
		return OpenFileAppend( relativePath, true );
	}
	common->FatalError( "idFileSystemLocal::OpenFileByMode: bad mode" );
	return nullptr;
}

/*
==============
idFileSystemLocal::CloseFile
==============
*/
void idFileSystemLocal::CloseFile( idFile *f ) {
	if ( searchPaths.empty() ) {
		common->FatalError( "Filesystem call made without initialization\n" );
	}
	delete f;
}

/*
==============================================================================

back ground loading

==============================================================================
*/

/*
===================
BackgroundDownload

Reads part of a file from a background thread.
===================
*/
THREAD_RETURN_TYPE BackgroundDownloadThread( void *parms ) {
	while ( true ) {
		Sys_EnterCriticalSection();
		backgroundDownload_t *bgl = fileSystemLocal.backgroundDownloads;
		if ( !bgl ) {
			Sys_LeaveCriticalSection();
			Sys_WaitForEvent();
			continue;
		}
		// remove this from the list
		fileSystemLocal.backgroundDownloads = bgl->next;
		Sys_LeaveCriticalSection();

		bgl->next = nullptr;

		if ( bgl->opcode == DLTYPE_FILE ) {
			// not through idFile, which counts what the main thread reads
			FILE *file =
				static_cast<idFile_Permanent *>( bgl->f )->GetFilePtr();

			if ( fseek( file, bgl->file.position, SEEK_SET ) != 0
				|| fread( bgl->file.buffer, bgl->file.length, 1, file ) != 1 ) {
				memset( bgl->file.buffer, 0, bgl->file.length );
			}
			bgl->completed = true;
		} else {
			// DLTYPE_URL, there is no HTTP client
			bgl->url.status = DL_FAILED;
			bgl->completed = true;
		}
	}
	return ( THREAD_RETURN_TYPE ) nullptr;
}

/*
=================
idFileSystemLocal::StartBackgroundReadThread
=================
*/
void idFileSystemLocal::StartBackgroundDownloadThread() {
	if ( !SYS_CAN_WAIT ) {
		return;
	}

	if ( !backgroundThread.threadHandle ) {
		Sys_CreateThread( BackgroundDownloadThread, nullptr, THREAD_NORMAL,
			backgroundThread, "backgroundDownload", g_threads,
			&g_thread_count );
		if ( !backgroundThread.threadHandle ) {
			common->Warning(
				"idFileSystemLocal::StartBackgroundDownloadThread: failed" );
		}
	} else {
		common->Printf( "background thread already running\n" );
	}
}

/*
=================
idFileSystemLocal::BackgroundDownload
=================
*/
void idFileSystemLocal::BackgroundDownload( backgroundDownload_t *bgl ) {
	if ( bgl->opcode == DLTYPE_FILE ) {
		if ( dynamic_cast<idFile_Permanent *>( bgl->f ) && SYS_CAN_WAIT ) {
			// add the bgl to the background download list
			Sys_EnterCriticalSection();
			bgl->next = backgroundDownloads;
			backgroundDownloads = bgl;
			Sys_TriggerEvent();
			Sys_LeaveCriticalSection();
		} else {
			// read zipped files directly, and all of them without a thread
			bgl->f->Seek( bgl->file.position, FS_SEEK_SET );
			bgl->f->Read( bgl->file.buffer, bgl->file.length );
			bgl->completed = true;
		}
	} else if ( !SYS_CAN_WAIT ) {
		bgl->url.status = DL_FAILED;
		bgl->completed = true;
	} else {
		Sys_EnterCriticalSection();
		bgl->next = backgroundDownloads;
		backgroundDownloads = bgl;
		Sys_TriggerEvent();
		Sys_LeaveCriticalSection();
	}
}

/*
=================
idFileSystemLocal::PerformingCopyFiles
=================
*/
bool idFileSystemLocal::PerformingCopyFiles() const {
	return fs_copyfiles.GetInteger() > 0;
}

/*
=================
idFileSystemLocal::FindDLL
=================
*/
void idFileSystemLocal::FindDLL( const char *name, char dllPath[MAX_OSPATH] ) {
	char  dllName[MAX_OSPATH];
	idStr path;

	sys->DLL_GetFileName( name, dllName, MAX_OSPATH );

	// from executable directory first - this is handy for developement
	path = Sys_EXEPath();
	path.StripFilename();
	path.AppendPath( dllName );
	idFile *dllFile = OpenExplicitFileRead( path );

	// code is never loaded from a pak file
	if ( !dllFile ) {
		dllFile = OpenFileReadFlags( dllName, FSFLAG_SEARCH_DIRS );
	}

	dllPath[0] = '\0';
	if ( dllFile ) {
		idStr::Copynz( dllPath, dllFile->GetFullPath(), MAX_OSPATH );
		CloseFile( dllFile );
	}
}

/*
================
idFileSystemLocal::ClearDirCache
================
*/
void idFileSystemLocal::ClearDirCache() {
	int i;

	dir_cache_index = 0;
	dir_cache_count = 0;
	for ( i = 0; i < MAX_CACHED_DIRS; i++ ) {
		dir_cache[i].Clear();
	}
}

/*
===============
idFileSystemLocal::HasD3XP
===============
*/
bool idFileSystemLocal::HasD3XP() {
	int       i;
	idStrList dirs, pk4s;
	idStr     gamepath;

	if ( d3xp == -1 ) {
		return false;
	} else if ( d3xp == 1 ) {
		return true;
	}

	// check for d3xp's d3xp/pak000.pk4 in any search path
	// checking wether the pak is loaded by checksum wouldn't be enough:
	// we may have a different fs_game right now but still need to reply that
	// it's installed
	const char *search[4];
	idFile     *pakfile;
	search[0] = fs_savepath.GetString();
	search[1] = fs_devpath.GetString();
	search[2] = fs_basepath.GetString();
	search[3] = fs_cdpath.GetString();
	for ( i = 0; i < 4; i++ ) {
		pakfile = OpenExplicitFileRead(
			BuildOSPath( search[i], "d3xp", "pak000.pk4" ) );
		if ( pakfile ) {
			CloseFile( pakfile );
			d3xp = 1;
			return true;
		}
	}

	// if we didn't find a pk4 file then the user might have unpacked so look
	// for default.cfg file that's the old way mostly used during developement.
	// don't think it hurts to leave it there
	ListOSFiles( fs_basepath.GetString(), "/", dirs );
	for ( i = 0; i < dirs.Num(); i++ ) {
		if ( dirs[i].Icmp( "d3xp" ) == 0 ) {
			gamepath =
				BuildOSPath( fs_savepath.GetString(), dirs[i], "default.cfg" );
			idFile *cfg = OpenExplicitFileRead( gamepath );
			if ( cfg ) {
				CloseFile( cfg );
				d3xp = 1;
				return true;
			}
		}
	}
	d3xp = -1;
	return false;
}

/*
===============
idFileSystemLocal::RunningD3XP
===============
*/
bool idFileSystemLocal::RunningD3XP() {
	// TODO: mark the checksum of the gold XP and check for it being referenced
	// ( for double mod support ) a simple fs_game check should be enough for
	// now..
	if ( !idStr::Icmp( fs_game.GetString(), "d3xp" )
		|| !idStr::Icmp( fs_game_base.GetString(), "d3xp" ) ) {
		return true;
	}
	return false;
}

/*
===============
idFileSystemLocal::MakeTemporaryFile
===============
*/
idFile *idFileSystemLocal::MakeTemporaryFile() {
	FILE *f = tmpfile();
	if ( !f ) {
		common->Warning(
			"idFileSystem::MakeTemporaryFile failed: %s", strerror( errno ) );
		return nullptr;
	}
	idFile_Permanent *file = new idFile_Permanent();
	file->o = f;
	file->name = "<tempfile>";
	file->fullPath = "<tempfile>";
	file->mode = ( 1 << FS_READ ) + ( 1 << FS_WRITE );
	file->fileSize = 0;
	return file;
}

/*
===============
idFileSystemLocal::FindFile
===============
*/
findFile_t idFileSystemLocal::FindFile(
	const char *path, bool scheduleAddons ) {
	pack_t *pak;
	idFile *f = OpenFileReadFlags( path,
		FSFLAG_SEARCH_DIRS | FSFLAG_SEARCH_PAKS | FSFLAG_SEARCH_ADDONS, &pak );
	if ( !f ) {
		return FIND_NO;
	}
	if ( !pak ) {
		// found in FS, not even in paks
		return FIND_YES;
	}
	// marking addons for inclusion on reload - may need to do that even when
	// already in the search path
	if ( scheduleAddons && pak->addon
		&& addonChecksums.FindIndex( pak->checksum ) < 0 ) {
		addonChecksums.Append( pak->checksum );
	}
	// an addon that's not on search list yet? that will require a restart
	if ( pak->addon && !pak->addon_search ) {
		delete f;
		return FIND_ADDON;
	}
	delete f;
	return FIND_YES;
}

/*
===============
idFileSystemLocal::GetNumMaps
account for actual decls and for addon maps
===============
*/
int idFileSystemLocal::GetNumMaps() {
	int ret = declManager->GetNumDecls( DECL_MAPDEF );

	// add to this all addon decls - coming from all addon packs ( searched or
	// not )
	for ( const auto *paths : { &searchPaths, &addonPaks } ) {
		for ( const searchpath_t &search : *paths ) {
			if ( search.pack && search.pack->addon_info ) {
				ret += static_cast<int>(
					search.pack->addon_info->mapDecls.size() );
			}
		}
	}
	return ret;
}

/*
===============
idFileSystemLocal::GetMapDecl
retrieve the decl dictionary, add a 'path' value
===============
*/
const idDict *idFileSystemLocal::GetMapDecl( int idecl ) {
	const int numdecls = declManager->GetNumDecls( DECL_MAPDEF );

	if ( idecl < 0 ) {
		return nullptr;
	}

	if ( idecl < numdecls ) {
		const idDeclEntityDef *mapDef = static_cast<const idDeclEntityDef *>(
			declManager->DeclByIndex( DECL_MAPDEF, idecl ) );
		if ( !mapDef ) {
			common->Error(
				"idFileSystemLocal::GetMapDecl %d: not found\n", idecl );
		}
		mapDict = mapDef->dict;
		mapDict.Set( "path", mapDef->GetName() );
		return &mapDict;
	}

	// each addon may have a bunch of map decls
	size_t index = idecl - numdecls;
	for ( const auto *paths : { &searchPaths, &addonPaks } ) {
		for ( const searchpath_t &search : *paths ) {
			if ( !search.pack || !search.pack->addon_info ) {
				continue;
			}

			const std::vector<idDict> &decls =
				search.pack->addon_info->mapDecls;
			if ( index < decls.size() ) {
				mapDict = decls[index];
				return &mapDict;
			}
			index -= decls.size();
		}
	}
	return nullptr;
}

/*
===============
idFileSystemLocal::FindMapScreenshot
===============
*/
void idFileSystemLocal::FindMapScreenshot(
	const char *path, char *buf, int len ) {
	idFile *file;
	idStr   mapname = path;

	mapname.StripPath();
	mapname.StripFileExtension();

	idStr::snPrintf( buf, len, "guis/assets/splash/%s.tga", mapname.c_str() );
	if ( ReadFile( buf, nullptr, nullptr ) == -1 ) {
		// try to extract from an addon
		file = OpenFileReadFlags( buf, FSFLAG_SEARCH_ADDONS );
		if ( file ) {
			// save it out to an addon splash directory
			std::vector<char> data( file->Length() );
			const int         length = file->Read( data.data(), data.size() );
			CloseFile( file );
			idStr::snPrintf(
				buf, len, "guis/assets/splash/addon/%s.tga", mapname.c_str() );
			WriteFile( buf, data.data(), length );
		} else {
			idStr::Copynz( buf, "guis/assets/splash/pdtempa", len );
		}
	}
}
