#include "../../idlib/precompiled.h"

#include <miniz.h>

#include "Golden.h"

/*
==============================================================================

    The file system: what is in a pk4, and what a path may reach

==============================================================================
*/

/*
================
idPakFiles

pk4 files in the save path, found by a restart of the file system and gone with
another
================
*/
class idPakFiles {
public:
	idPakFiles();
	~idPakFiles();

	static void Write( const char *pak, const char *name, const char *text );
	static int Checksum( const char *pak );

	static constexpr const char *PAKS[] = {
		"aaa.pk4",
		"bbb.pk4",
		"ccc.pk4",
		"addon.pk4",
	};
};

/*
================
SavePath
================
*/
static idStr SavePath( const char *file ) {
	return fileSystem->RelativePathToOSPath( file, "fs_savepath" );
}

void idPakFiles::Write( const char *pak, const char *name, const char *text ) {
	const idStr path = SavePath( pak );

	fileSystem->CreateOSPath( path );
	CHECK( mz_zip_add_mem_to_archive_file_in_place(
		path, name, text, strlen( text ), nullptr, 0, MZ_BEST_COMPRESSION ) );
}

// as the console command "path" prints it
int idPakFiles::Checksum( const char *pak ) {
	idGolden::BeginLog();
	cvarSystem->SetCVarBool( "developer", true );
	idGolden::Command( "path\n" );
	cvarSystem->SetCVarBool( "developer", false );

	const idStr  log = idGolden::EndLog();
	const int    line = log.Find( pak );
	unsigned int checksum = 0;

	if ( line >= 0 ) {
		sscanf( strstr( log.c_str() + line, "0x" ), "0x%x", &checksum );
	}
	return static_cast<int>( checksum );
}

idPakFiles::idPakFiles() {
	Write( "aaa.pk4", "test/one.txt", "one in aaa" );
	Write( "aaa.pk4", "Test/Only.txt", "only in aaa" );
	Write( "bbb.pk4", "test/one.txt", "one in bbb" );
	Write( "ccc.pk4", "test/one.txt", "one in ccc" );
	Write( "addon.pk4", "test/addon.txt", "in the addon" );
	Write( "addon.pk4", "addon.conf",
		"addonDef { } mapDef test/addonmap { \"name\" \"A map\" }" );
	fileSystem->Restart();
}

idPakFiles::~idPakFiles() {
	for ( const char *pak : PAKS ) {
		fileSystem->RemoveFile( pak );
	}
	fileSystem->Restart();
}

TEST( files, SearchOrder ) {
	const idPakFiles paks;

	CHECK( idGolden::ReadFile( "test/one.txt" ) == "one in ccc" );
	CHECK( idGolden::ReadFile( "TEST\\only.TXT" ) == "only in aaa" );
	CHECK( fileSystem->FileIsInPAK( "/test/one.txt" ) );
	CHECK( !fileSystem->FileIsInPAK( "test/two.txt" ) );

	// the lists of both have it once
	idFileList *list = fileSystem->ListFiles( "test", ".txt", true );
	CHECK( list->GetNumFiles() == 2 );
	fileSystem->FreeFileList( list );
}

TEST( files, Addon ) {
	const int numMaps = fileSystem->GetNumMaps();
	{
		const idPakFiles paks;

		// it is known, but its files are not there yet
		CHECK( fileSystem->ReadFile( "test/addon.txt", nullptr ) == -1 );
		CHECK( fileSystem->FindFile( "test/addon.txt" ) == FIND_ADDON );
		CHECK( fileSystem->GetNumMaps() == numMaps + 1 );
		CHECK( fileSystem->GetMapDecl( numMaps + 1 ) == nullptr );

		const idDict *map = fileSystem->GetMapDecl( numMaps );
		CHECK( map && !idStr::Cmp( map->GetString( "name" ), "A map" ) );

		// ask for it
		fileSystem->FindFile( "test/addon.txt", true );
		fileSystem->Restart();
		CHECK( idGolden::ReadFile( "test/addon.txt" ) == "in the addon" );
	}
	CHECK( fileSystem->GetNumMaps() == numMaps );
}

// a pure server decides which pak is searched first
TEST( files, PureOrder ) {
	const idPakFiles paks;
	const int        aaa = idPakFiles::Checksum( "aaa.pk4" );
	const int        bbb = idPakFiles::Checksum( "bbb.pk4" );

	CHECK( aaa && bbb && aaa != bbb );

	// named twice, by a server that wants us to search forever
	const int checksums[MAX_PURE_PAKS] = { bbb, bbb, aaa };
	fileSystem->SetRestartChecksums( checksums );
	cvarSystem->SetCVarBool( "fs_restrict", true );
	fileSystem->Restart();

	CHECK( idGolden::ReadFile( "test/one.txt" ) == "one in bbb" );
	CHECK( idGolden::ReadFile( "test/only.txt" ) == "only in aaa" );

	int pure[MAX_PURE_PAKS];
	fileSystem->GetPureServerChecksums( pure );
	CHECK( pure[0] == bbb && pure[1] == aaa && pure[2] == 0 );

	cvarSystem->SetCVarBool( "fs_restrict", false );
	fileSystem->ClearPureChecksums();
}

TEST( files, LeaveTheDirectory ) {
	const char  text[] = "text";
	const idStr outside = SavePath( "../outside.txt" );

	CHECK( fileSystem->WriteFile( "../outside.txt", text, 4 ) == -1 );
	CHECK( fileSystem->OpenFileAppend( "test/../../outside.txt" ) == nullptr );
	CHECK( fileSystem->OpenExplicitFileRead( outside ) == nullptr );

	// one that somebody else has there
	idFile *file = fileSystem->OpenExplicitFileWrite(
		fileSystem->BuildOSPath( cvarSystem->GetCVarString( "fs_savepath" ),
			"elsewhere", "there.txt" ) );
	CHECK( file != nullptr );
	fileSystem->CloseFile( file );
	CHECK( fileSystem->ReadFile( "../elsewhere/there.txt", nullptr ) == -1 );

	fileSystem->RemoveFile( "../elsewhere/there.txt" );
	const idStr there = fileSystem->BuildOSPath(
		cvarSystem->GetCVarString( "fs_savepath" ), "elsewhere", "there.txt" );
	file = fileSystem->OpenExplicitFileRead( there );
	CHECK( file != nullptr );
	if ( file ) {
		fileSystem->CloseFile( file );
	}
	remove( there );
}

TEST( files, RelativePath ) {
	const auto relative = []( const char *path ) {
		return idStr( fileSystem->OSPathToRelativePath( path ) );
	};

	CHECK( relative( "//server/doom/base/models/a.tga" ) == "models/a.tga" );
	CHECK( relative( "C:\\doom\\base\\models\\a.tga" ) == "models\\a.tga" );
	CHECK( relative( "/database/base/a.tga" ) == "a.tga" );
	CHECK( relative( "/somewhere/a.tga" ) == "" );

	idStr name;
	name.Fill( 'x', 5000 );
	CHECK( relative( "/base/" + name ).Length() == MAX_STRING_CHARS - 1 );
}
