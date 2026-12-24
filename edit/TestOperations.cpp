// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditSession.h"
#include "EditTest.h"
#include "Operations.h"

namespace fs = std::filesystem;

/*
================
TestFiles

Those that the parameters name, or all of the project
================
*/
static editResult_t<std::vector<fs::path>> TestFiles(
	const idEditProject &project, const idEditParms &parms ) {
	std::vector<fs::path> files;

	for ( const idJson &name : parms.Get( "files" ).GetArray() ) {
		files.push_back( fs::absolute( name.GetUTF8() ).lexically_normal() );
	}
	if ( !files.empty() ) {
		return files;
	}

	std::error_code error;
	const fs::path  folder = project.folder / idEditProject::TEST_FOLDER;
	for ( fs::recursive_directory_iterator entry( folder, error ), end;
		!error && entry != end; entry.increment( error ) ) {
		if ( entry->path().extension() == ".jsonl" ) {
			files.push_back( entry->path() );
		}
	}
	if ( files.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "the project has no tests",
			.file = folder.string(),
			.hint = "a test is in a .jsonl file there, `sk4 test run --help` "
					"tells how it looks" } );
	}
	std::ranges::sort( files );
	return files;
}

/*
================
FindTests
================
*/
static editResult_t<std::vector<editTest_t>> FindTests(
	idEditSession &session, const idEditParms &parms ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}
	const auto files = TestFiles( **project, parms );
	if ( !files ) {
		return std::unexpected( files.error() );
	}

	const std::string pattern =
		parms.Has( "name" ) ? parms.GetString( "name" ) : "*";

	std::vector<editTest_t> found;
	for ( const fs::path &file : *files ) {
		auto tests = EditTest_ReadFile( file,
			file.lexically_proximate( ( *project )->folder ).string(),
			session.Operations() );
		if ( !tests ) {
			return std::unexpected( tests.error() );
		}

		for ( editTest_t &test : *tests ) {
			if ( idStr::Filter( pattern.c_str(), test.name.c_str(), false ) ) {
				found.push_back( std::move( test ) );
			}
		}
	}
	if ( found.empty() ) {
		return EditFail(
			EDIT_NOT_FOUND, "no test has a name like \"" + pattern + "\"" );
	}
	return found;
}

/*
================
TestList
================
*/
static editResult_t<idJson> TestList(
	idEditSession &session, const idEditParms &parms ) {
	return FindTests( session, parms )
		.transform( []( const std::vector<editTest_t> &tests ) {
			idJson list = idJson::Array();

			for ( const editTest_t &test : tests ) {
				list.Append( idJson::Object( {
					{ "file", idJson::FromUTF8( test.file ) },
					{ "line", test.line },
					{ "test", test.name },
				} ) );
			}
			return idJson::Object( { { "tests", std::move( list ) } } );
		} );
}

/*
================
TestRun
================
*/
static editResult_t<idJson> TestRun(
	idEditSession &session, const idEditParms &parms ) {
	const auto tests = FindTests( session, parms );
	if ( !tests ) {
		return std::unexpected( tests.error() );
	}
	const fs::path folder = ( *session.GetProject() )->folder
		/ idEditProject::LOCAL_FOLDER / "tests";

	idJson      list = idJson::Array();
	std::string summary;
	int         failed = 0;
	for ( const editTest_t &test : *tests ) {
		std::string file = fs::path( test.file ).replace_extension().string();
		std::ranges::replace( file, '/', '_' );

		editTestResult_t result =
			EditTest_Run( session, test, folder / file / test.FolderName() );
		common->Printf( "%s: %s: %s\n", test.file.c_str(), test.name.c_str(),
			result.hasPassed ? "passed" : "failed" );

		if ( !result.hasPassed ) {
			failed++;
			summary += "\n" + test.file + ":" + std::to_string( result.line )
				+ ": " + test.name + ": " + result.message;
		}
		list.Append( std::move( result.json ) );
	}

	const int count = static_cast<int>( tests->size() );
	idJson    json = idJson::Object( {
        { "passed", count - failed },
        { "failed", failed },
        { "tests", std::move( list ) },
    } );
	if ( !failed ) {
		return json;
	}
	return std::unexpected( editError_t{ .code = EDIT_TESTS_FAILED,
		.message = std::to_string( failed ) + " of " + std::to_string( count )
			+ ( count == 1 ? " test failed" : " tests failed" ) + summary,
		.hint =
			"a log, the state and a picture of each are in " + folder.string(),
		.details = std::move( json ) } );
}

/*
================
Test_AddOperations
================
*/
void Test_AddOperations( idEditOperationTable &table ) {
	const std::vector<editParm_t> which = {
		{ .name = "files",
			.help = "the files with the tests, all `tests/**/*.jsonl` of the "
					"project by default",
			.type = EDIT_LIST,
			.defaultValue = idJson::Array(),
			.positional = true,
			.elements = EDIT_PATH },
		{ .name = "name",
			.help = "only tests with a name like this, with * and ?" },
	};

	table.Add( {
		.name = "test.run",
		.help = "Run the tests of the project, each in a game of its own. "
				"{\"test\": \"<name>\"} on a line begins one, with the "
				"parameters of `game.start` beside it, like \"map\". The lines "
				"that follow are those of `sk4 batch`, and the first that "
				"fails ends the test. Its log, the state of the game and a "
				"picture are in `.sk4/tests` of the project then.",
		.parms = which,
		.function = TestRun,
	} );

	table.Add( {
		.name = "test.list",
		.help = "List the tests of the project.",
		.parms = which,
		.function = TestList,
		.text = "tests",
	} );
}
