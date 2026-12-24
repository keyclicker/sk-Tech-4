// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditProject.h"
#include "../../sys/sys_process.h"
#include "../Test.h"
#include "TestFolder.h"

namespace fs = std::filesystem;

TEST( project, create ) {
	const idTestFolder folder( "create" );

	idEditProject project;
	project.folder = folder.path / "new";
	project.name = "Caf\xe9 & Bar 2";
	project.game = "d3xp";
	project.startMap = "game/a";
	CHECK( project.Create( false ).has_value() );
	CHECK_EQ( project.content.c_str(), "caf____bar_2" );
	CHECK( fs::is_directory( project.folder / project.content ) );

	// only told of in a dry run
	idEditProject dry = project;
	dry.folder = folder.path / "dry";
	const auto files = dry.Create( true );
	CHECK( files.has_value() );
	CHECK_EQ( files->size(), 2 );
	CHECK_EQ( files->back().diff.c_str(),
		"--- /dev/null\n+++ b/.gitignore\n@@ -0,0 +1,1 @@\n+.sk4/\n" );
	CHECK( !fs::exists( dry.folder ) );

	const auto opened = idEditProject::Open( project.folder );
	CHECK( opened.has_value() );
	CHECK( opened && opened->ToJson() == project.ToJson() );

	// nothing is overwritten
	CHECK_EQ( project.Create( false ).error().code, EDIT_ALREADY_EXISTS );

	for ( const char *content : { "base", "demo", "a/b", "..", "Upper" } ) {
		project.folder = folder.path / "other";
		project.content = content;
		CHECK_EQ(
			project.Create( false ).error().code, EDIT_INVALID_PARAMETER );
		CHECK( !fs::exists( project.folder ) );
	}
}

TEST( project, damaged ) {
	const idTestFolder folder( "damaged" );

	const auto errorOf = [&]( const char *text ) {
		folder.Write( idEditProject::FILE_NAME, text );
		const auto project = idEditProject::Open( folder.path );
		CHECK( !project );
		return project ? editError_t{} : project.error();
	};

	CHECK_EQ(
		idEditProject::Open( folder.path ).error().code, EDIT_NO_PROJECT );
	CHECK_EQ( errorOf( "{\n\"name\": }" ).line, 2 );
	CHECK_EQ( errorOf( "[]" ).code, EDIT_INVALID_FILE );
	CHECK_EQ( errorOf( R"({ "name": "a" })" ).message.c_str(),
		"\"content\" has to be a string" );
	CHECK_EQ( errorOf( R"({ "name": "a", "content": "../b" })" ).code,
		EDIT_INVALID_FILE );
	CHECK_EQ( errorOf( R"({ "name": "a", "content": "a", "game": "x" })" ).code,
		EDIT_INVALID_FILE );
}

TEST( project, variables ) {
	const idTestFolder folder( "variables" );
	idEditProject      project;

	const auto baseOf = [&] {
		for ( const auto &[name, value] :
			EditData_Variables( folder.path, &project ) ) {
			if ( name == "fs_game_base" ) {
				return value;
			}
		}
		return std::string();
	};

	CHECK( !EditData_IsValid( folder.path ) );

	// a project for the full game plays on the demo
	folder.Write( "demo/demo00.pk4", "" );
	CHECK( EditData_IsValid( folder.path ) );
	CHECK_EQ( baseOf().c_str(), "demo" );

	folder.Write( "base/pak000.pk4", "" );
	CHECK_EQ( baseOf().c_str(), "" );

	project.game = "d3xp";
	CHECK_EQ( baseOf().c_str(), "d3xp" );
}

#ifndef __EMSCRIPTEN__

TEST( process, run ) {
	std::vector<std::string> lines;
	const auto               run = [&]( const char *script, double timeout ) {
        lines.clear();
        return Sys_RunProcess( { "/bin/sh", "-c", script }, timeout,
						  [&]( std::string_view line ) { lines.emplace_back( line ); } );
	};

	sysProcessResult_t result =
		run( "echo a; echo b >&2; printf c; exit 3", 0 );
	CHECK_EQ( result.end, PROCESS_EXITED );
	CHECK_EQ( result.code, 3 );
	CHECK( ( lines == std::vector<std::string>{ "a", "b", "c" } ) );

	// it has no input to wait for
	CHECK_EQ( run( "cat", 10 ).end, PROCESS_EXITED );

	result = run( "kill -KILL $$", 0 );
	CHECK_EQ( result.end, PROCESS_CRASHED );
	CHECK_EQ( result.code, 9 );

	CHECK_EQ( run( "echo a; exec sleep 60", 0.1 ).end, PROCESS_TIMED_OUT );
	CHECK_EQ( lines.size(), 1 );

	result = Sys_RunProcess( { "/no/such/program" }, 0, {} );
	CHECK_EQ( result.end, PROCESS_NOT_STARTED );
	CHECK( !result.error.empty() );
}

// a program with a line to us at file 3, as the engine has it
TEST( process, channel ) {
	const idTestFolder folder( "channel" );
	const auto         start = [&]( const char *script ) {
        return idSysProcess::Start( {
					.command = { "/bin/sh", "-c", script },
					.environment = { "GREETING=hello" },
					.log = ( folder.path / "log" ).string(),
        } );
	};

	auto process = start(
		R"(echo logged; read -r a <&3; echo $GREETING $a >&3; cat <&3)" );
	CHECK( process.has_value() );

	std::string   line;
	idSysChannel &channel = ( *process )->Channel();
	CHECK_EQ( channel.Receive( line, 0.05 ), CHANNEL_TIMED_OUT );
	CHECK( channel.Send( "you" ) );
	CHECK_EQ( channel.Receive( line, 10.0 ), CHANNEL_LINE );
	CHECK_EQ( line.c_str(), "hello you" );

	CHECK( !( *process )->Wait( 0.0 ) );
	channel.Finish();
	const auto result = ( *process )->Wait( 10.0 );
	CHECK( result.has_value() );
	CHECK_EQ( result->end, PROCESS_EXITED );
	CHECK_EQ( channel.Receive( line, 10.0 ), CHANNEL_CLOSED );

	std::ifstream log( folder.path / "log" );
	std::getline( log, line );
	CHECK_EQ( line.c_str(), "logged" );

	// one that doesn't listen
	process = start( "exec sleep 60" );
	( *process )->Abort();
	CHECK_EQ( ( *process )->Wait( 10.0 )->end, PROCESS_CRASHED );

	CHECK( !idSysProcess::Start(
		{ .command = { "/no/such/program" }, .log = "/dev/null" } ) );
}

TEST( process, lock ) {
	const idTestFolder folder( "lock" );
	const std::string  path = ( folder.path / "lock" ).string();

	auto first = idSysLock::Take( path );
	CHECK( first != nullptr );
	CHECK( idSysLock::Take( path ) == nullptr );
	first.reset();
	CHECK( idSysLock::Take( path ) != nullptr );
}

#endif
