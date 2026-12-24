// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditSession.h"
#include "EditTest.h"

namespace fs = std::filesystem;

/*
==============================================================================

    Reading

==============================================================================
*/

std::string editTest_t::FolderName() const {
	std::string folder;

	for ( const char letter : name ) {
		if ( idStr::CharIsAlpha( letter ) || idStr::CharIsNumeric( letter ) ) {
			folder += idStr::ToLower( letter );
		} else if ( !folder.empty() && folder.back() != '-' ) {
			folder += '-';
		}
	}
	if ( folder.ends_with( '-' ) ) {
		folder.pop_back();
	}
	return folder.empty() ? "test" : folder;
}

/*
================
ParseStart

The line that begins a test
================
*/
static editResult_t<editTest_t> ParseStart(
	const idJson &json, const idEditOperationTable &table ) {
	editTest_t test;

	for ( const auto &[name, value] : json.GetObject() ) {
		if ( name != "test" ) {
			test.start.Set( name, value );
			continue;
		}

		const auto text = value.IsString() ? value.GetText() : std::nullopt;
		if ( !text || text->empty() ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"\"test\" has to be a name in Latin-1" );
		}
		test.name = *text;
	}

	return table.Find( "game.start" )
		->Check( test.start )
		.transform( [&]( const idEditParms & ) { return test; } );
}

/*
================
CheckCall

Is this something that a test can do?
================
*/
static editResult_t<void> CheckCall(
	const editCall_t &call, const idEditOperationTable &table ) {
	const idEditOperation *operation = table.Find( call.operation );

	if ( !operation ) {
		return EditFail( EDIT_UNKNOWN_OPERATION,
			"there is no operation \"" + call.operation + "\"" );
	}
	if ( operation->changes || call.operation.starts_with( "test." ) ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			call.operation + " is not for a test, which changes no files" );
	}
	return operation->Check( call.parms ).transform( []( const auto & ) {} );
}

/*
================
EditTest_ReadFile
================
*/
editResult_t<std::vector<editTest_t>> EditTest_ReadFile( const fs::path &path,
	const std::string &name, const idEditOperationTable &table ) {
	std::ifstream file( path, std::ios::binary );
	if ( !file || fs::is_directory( path ) ) {
		return EditFail( EDIT_NOT_FOUND, "there is no such file", name );
	}

	std::vector<editTest_t> tests;
	int                     number = 0;

	const auto readLine = [&]( const std::string &line ) -> editResult_t<void> {
		const auto json = EditBatch_ParseJson( line );

		if ( json && json->IsObject() && json->Find( "test" ) ) {
			auto test = ParseStart( *json, table );
			if ( !test ) {
				return std::unexpected( test.error() );
			}
			test->file = name;
			test->line = number;

			if ( std::ranges::contains(
					 tests, test->FolderName(), &editTest_t::FolderName ) ) {
				return EditFail( EDIT_ALREADY_EXISTS,
					"the file has a test with this name, or almost" );
			}
			tests.push_back( *std::move( test ) );
			return {};
		}

		const auto call = EditBatch_ParseLine( line );
		if ( !call ) {
			return std::unexpected( call.error() );
		}
		if ( tests.empty() ) {
			return std::unexpected( editError_t{ .code = EDIT_INVALID_FILE,
				.message = "no test has begun",
				.hint = "{\"test\": \"<name>\"} begins one" } );
		}
		tests.back().lines.push_back( { number, *call } );
		return CheckCall( *call, table );
	};

	for ( std::string line; std::getline( file, line ); ) {
		number++;

		const size_t begin = line.find_first_not_of( " \t\r" );
		if ( begin == line.npos || line.substr( begin ).starts_with( "//" ) ) {
			continue;
		}
		if ( const auto read = readLine( line ); !read ) {
			editError_t error = read.error();
			error.code = EDIT_INVALID_FILE;
			error.file = name;
			error.line = number;
			return std::unexpected( std::move( error ) );
		}
	}
	return tests;
}

/*
==============================================================================

    Running

==============================================================================
*/

struct testFailure_t {
	editError_t error;
	size_t      lines; // that have run, with the one that failed
};

/*
================
PlayLines

Start the game of a test and run its first lines, until one fails
================
*/
static std::optional<testFailure_t> PlayLines( idEditSession &session,
	const editTest_t &test, const idJson &start, size_t count,
	std::vector<editWarning_t> &warnings, std::string &log ) {
	const auto run = [&]( std::string_view operation, const idJson &parms ) {
		editAnswer_t answer = session.Run( operation, parms );
		warnings.append_range( answer.warnings );
		return answer.result;
	};

	// the log is there even if the game is not
	const auto    started = run( "game.start", start );
	const idJson *path = started ? started->Find( "log" )
								 : started.error().details.Find( "log" );
	log = path ? path->GetUTF8() : "";
	if ( !started ) {
		return testFailure_t{ started.error(), 0 };
	}

	for ( size_t i = 0; i < count; i++ ) {
		const editCall_t &call = test.lines[i].call;
		if ( const auto result = run( call.operation, call.parms ); !result ) {
			return testFailure_t{ result.error(), i + 1 };
		}
	}
	return std::nullopt;
}

/*
================
WritePicture

What the player sees where the test has failed. Most tests draw nothing, but
the same lines give the same game, so it is played again with a renderer
================
*/
static editResult_t<void> WritePicture( const idEditSession &session,
	idEditSession &played, const editTest_t &test, size_t lines,
	const fs::path &path ) {
	const auto take = [&]( idEditSession &from ) {
		return from
			.Run( "game.picture",
				idJson::Object(
					{ { "path", idJson::FromUTF8( path.string() ) } } ) )
			.result.transform( []( const idJson & ) {} );
	};

	const idJson *draw = test.start.Find( "draw" );
	if ( draw && *draw != idJson( "none" ) ) {
		return take( played );
	}

	idJson start = test.start;
	start.Set( "draw", "gl" );

	idEditSession              again = session.Separate();
	std::vector<editWarning_t> warnings;
	std::string                log;
	const auto failure = PlayLines( again, test, start, lines, warnings, log );
	if ( failure && !again.Game() ) {
		return std::unexpected( failure->error );
	}
	return take( again );
}

/*
================
WriteState

The state of the game, all its entities, and all about the one that the line
was about
================
*/
static bool WriteState( idEditSession &played, const editTest_t &test,
	size_t lines, const fs::path &path ) {
	const auto state = played.AskGame( "game.state", idJson::Object() );
	const auto found = played.AskGame( "game.find", idJson::Object() );
	if ( !state || !found ) {
		return false;
	}

	idJson json = idJson::Object( {
		{ "state", *state },
		{ "entities", *found->Find( "entities" ) },
	} );
	if ( lines ) {
		const idJson &parms = test.lines[lines - 1].call.parms;
		if ( const idJson *entity = parms.Find( "entity" ) ) {
			const auto about = played.AskGame(
				"game.get", idJson::Object( { { "entity", *entity } } ) );
			if ( about ) {
				json.Set( "entity", *about );
			}
		}
	}

	std::ofstream file( path, std::ios::binary );
	file << json.Write( true ) << "\n";
	return file.good();
}

/*
================
EditTest_Run
================
*/
editTestResult_t EditTest_Run( const idEditSession &session,
	const editTest_t &test, const fs::path &folder ) {
	// nothing of an earlier run
	std::error_code error;
	fs::remove_all( folder, error );

	idEditSession              played = session.Separate();
	std::vector<editWarning_t> warnings;
	std::string                log;
	auto                       failure =
		PlayLines( played, test, test.start, test.lines.size(), warnings, log );

	// a game that crashes at its end has a bug as well
	const bool isRunning = played.Game().has_value();
	if ( !failure && isRunning ) {
		if ( const auto stopped = played.StopGame(); !stopped ) {
			failure = { stopped.error(), test.lines.size() };
		}
	}

	idJson json = idJson::Object( {
		{ "file", idJson::FromUTF8( test.file ) },
		{ "test", test.name },
		{ "passed", !failure },
	} );

	const auto addWarnings = [&] {
		idJson list = idJson::Array();
		for ( const editWarning_t &warning : warnings ) {
			list.Append( EditWarning_ToJson( warning ) );
		}
		json.Set( "warnings", std::move( list ) );
	};
	if ( !failure ) {
		addWarnings();
		return { true, std::move( json ) };
	}

	const int line =
		failure->lines ? test.lines[failure->lines - 1].number : test.line;
	json.Set( "line", line );
	json.Set( "error", EditError_ToJson( failure->error ) );

	// what there is to see
	idJson files = idJson::Array();
	fs::create_directories( folder, error );
	const auto addFile = [&]( const fs::path &path ) {
		files.Append( idJson::FromUTF8( path.string() ) );
	};

	if ( played.Game() ) {
		if ( WriteState(
				 played, test, failure->lines, folder / "state.json" ) ) {
			addFile( folder / "state.json" );
		}

		const auto picture = WritePicture(
			session, played, test, failure->lines, folder / "picture.png" );
		if ( picture ) {
			addFile( folder / "picture.png" );
		} else {
			warnings.push_back(
				{ "there is no picture: " + picture.error().message } );
		}

		// so that the log is complete
		played.DropGame();
	}
	if ( fs::copy_file( log, folder / "log.txt", error ) ) {
		addFile( folder / "log.txt" );
	}

	json.Set( "files", std::move( files ) );
	addWarnings();
	return { false, std::move( json ), line, failure->error.message };
}
