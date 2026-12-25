// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditGesture.h"
#include "../../edit/EditRecovery.h"
#include "../../edit/EditSession.h"
#include "../Test.h"
#include "TestFolder.h"

namespace fs = std::filesystem;

/*
==============================================================================

    Sessions that change documents

    The files of the game are in the memory of the test system, those of the
    project on disk.

==============================================================================
*/

class idNoEngine final : public idEditEngine {
public:
	std::expected<void, editError_t> Start(
		editNeeds_t, const editVariables_t & ) override {
		return {};
	}
	std::vector<std::string> TakeWarnings() override { return {}; }
};

// add a text to files, which are made if they aren't there, and maybe fail
static editResult_t<idJson> Append(
	idEditSession &session, const idEditParms &parms ) {
	const std::string text = parms.GetString( "text" );

	for ( const std::string &path : parms.GetStrings( "paths" ) ) {
		const auto document = session.Documents().Open( path );

		if ( !document ) {
			if ( const auto made = session.Documents().Create( path, text );
				!made ) {
				return std::unexpected( made.error() );
			}
			continue;
		}
		const size_t end = ( *document )->Text().Bytes().size();
		if ( const auto changed =
				 ( *document )->Change( { { end, "", text } } );
			!changed ) {
			return std::unexpected( changed.error() );
		}
	}
	if ( text == "error" ) {
		common->Error( "it broke" );
	}
	if ( text == "fail" ) {
		return EditFail( EDIT_NOT_FOUND, "gone" );
	}
	return idJson::Object();
}

static const idEditOperationTable &Table() {
	static const idEditOperationTable table = [] {
		idEditOperationTable made;

		made.Add( { .name = "test.append",
			.help = "",
			.parms = { { .name = "text", .help = "" },
				{ .name = "paths", .help = "", .type = EDIT_LIST } },
			.changes = true,
			.function = Append } );
		made.Add( { .name = "test.write",
			.help = "",
			.changes = true,
			.writesFiles = true,
			.function = []( idEditSession &, const idEditParms & )
				-> editResult_t<idJson> { return idJson::Object(); } } );
		return made;
	}();
	return table;
}

// a session in a project that has `own.txt`, over a game with `game.txt`
class idTestSession {
public:
	explicit idTestSession( editSaving_t saving )
		: folder( "documents" ), session( Table(), engine, [&] {
			  folder.Write(
				  "project.json", R"({ "name": "Test", "content": "test" })" );
			  folder.Write( "test/own.txt", "own\n" );
			  fileSystem->WriteFile( "game.txt", "game\n", 5 );
			  return editSettings_t{
				  .project = folder.path, .saving = saving, .author = "me"
			  };
		  }() ) {}

	~idTestSession() { fileSystem->RemoveFile( "game.txt" ); }

	editAnswer_t Append(
		const char *text, std::initializer_list<const char *> paths ) {
		idJson list = idJson::Array();
		for ( const char *path : paths ) {
			list.Append( path );
		}
		return session.Run( "test.append",
			idJson::Object( { { "text", text }, { "paths", list } } ) );
	}

	const std::string &Text( const char *path ) {
		return ( *session.Documents().Open( path ) )->Text().Bytes();
	}

	idNoEngine    engine;
	idTestFolder  folder;
	idEditSession session;
};

static editErrorCode_t CodeOf( const editAnswer_t &answer ) {
	return answer.result ? EDIT_NUM_ERROR_CODES : answer.result.error().code;
}

TEST( documents, save ) {
	idTestSession test( EDIT_SAVE_EACH );

	// a file of the game becomes one of the project, a new one is made
	const editAnswer_t answer =
		test.Append( "x\n", { "game.txt", "sub/New.txt" } );
	CHECK( answer.result.has_value() );
	CHECK_EQ( test.folder.Read( "test/game.txt" ).c_str(), "game\nx\n" );
	CHECK_EQ( test.folder.Read( "test/sub/new.txt" ).c_str(), "x\n" );

	const idJson &files = *answer.result->Find( "files" );
	CHECK_EQ( files.GetArray().size(), 2 );
	CHECK_EQ( files.GetArray()[0].Write().c_str(),
		idJson::Object( { { "path", "game.txt" },
							{ "file", test.folder.File( "test/game.txt" ) },
							{ "new", true } } )
			.Write()
			.c_str() );

	// from now on it is changed in place
	const editAnswer_t again = test.Append( "y\n", { "game.txt" } );
	CHECK( !again.result->Find( "files" )
			->GetArray()[0]
			.Find( "new" )
			->GetBool() );
	CHECK_EQ( test.folder.Read( "test/game.txt" ).c_str(), "game\nx\ny\n" );

	const std::vector<editStep_t> &steps = test.session.History().Steps();
	CHECK_EQ( steps.back().name.c_str(), "test.append" );
	CHECK_EQ( steps.back().author.c_str(), "me" );
}

// whatever goes wrong, all is as it was
TEST( documents, failure ) {
	idTestSession test( EDIT_SAVE_EACH );
	const auto    bytes = [&]( const char *path ) {
        return ( *test.session.Documents().Open( path ) )->Text().Bytes();
	};

	for ( const char *text : { "fail", "error" } ) {
		CHECK( !test.Append( text, { "game.txt", "new.txt" } ).result );
		CHECK_EQ( bytes( "game.txt" ).c_str(), "game\n" );
		CHECK( !test.session.Documents().Open( "new.txt" ) );
		CHECK_EQ( test.session.History().Steps().size(), 0 );
	}
	CHECK_EQ( test.folder.NumFiles(), 2 );
	CHECK_EQ( test.folder.Read( "test/game.txt" ).c_str(), "" );

	// a folder in the way of the second file: the first is taken back
	fs::create_directories( test.folder.path / "test/sub/a.txt/x" );
	CHECK( !test.Append( "x", { "own.txt", "sub/a.txt" } ).result );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );
	CHECK_EQ( bytes( "own.txt" ).c_str(), "own\n" );

	for ( const char *path : { "", "/etc/x", "../x", "a/../../x", "a/" } ) {
		CHECK_EQ(
			CodeOf( test.Append( "x", { path } ) ), EDIT_INVALID_PARAMETER );
	}
}

// The last file can't be written, which nobody knows before the others are
TEST( documents, halfway ) {
	idTestSession test( EDIT_SAVE_EACH );
	test.folder.Write( "test/blocked", "no folder\n" );

	const editAnswer_t answer = test.Append(
		"x\n", { "own.txt", "game.txt", "new.txt", "blocked/a.txt" } );
	CHECK_EQ( CodeOf( answer ), EDIT_FILE_ERROR );
	CHECK( !answer.result.error().message.contains( "keeps its change" ) );

	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );
	CHECK( !fs::exists( test.folder.path / "test/game.txt" ) );
	CHECK( !fs::exists( test.folder.path / "test/new.txt" ) );
	CHECK_EQ( test.folder.Read( "test/blocked" ).c_str(), "no folder\n" );

	// and the session goes on from what is on disk
	CHECK( test.Append( "y\n", { "own.txt", "new.txt" } ).result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\ny\n" );
	CHECK_EQ( test.folder.Read( "test/new.txt" ).c_str(), "y\n" );
}

// somebody else works on the files, too
TEST( documents, changedOnDisk ) {
	idTestSession test( EDIT_SAVE_AT_END );

	CHECK( test.Append( "", { "own.txt" } ).result.has_value() );
	test.folder.Write( "test/own.txt", "theirs\n" );
	CHECK( test.Append( "mine\n", { "own.txt" } ).result.has_value() );

	// it had no changes, so it was read again. Now it has
	test.folder.Write( "test/own.txt", "theirs again\n" );
	CHECK_EQ( CodeOf( test.session.Finish() ), EDIT_CHANGED_ON_DISK );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "theirs again\n" );
}

TEST( documents, dryRun ) {
	idTestSession test( EDIT_SAVE_NEVER );

	const editAnswer_t answer = test.Append( "x\n", { "own.txt" } );
	CHECK( answer.result->Find( "dryRun" )->GetBool() );
	CHECK_EQ( answer.result->Find( "files" )
				  ->GetArray()[0]
				  .Find( "diff" )
				  ->GetUTF8()
				  .c_str(),
		"--- a/own.txt\n+++ b/own.txt\n@@ -1,1 +1,2 @@\n own\n+x\n" );

	// the next operation goes on from there, and has only its own diff
	const editAnswer_t next = test.Append( "y\n", { "own.txt" } );
	CHECK( next.result->Write().contains( "@@ -1,2 +1,3 @@" ) );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );
}

TEST( documents, atomic ) {
	idTestSession test( EDIT_SAVE_AT_END );

	CHECK( test.Append( "1\n", { "own.txt" } ).result.has_value() );
	CHECK( test.Append( "2\n", { "own.txt", "game.txt" } ).result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );
	CHECK( test.session.Documents().FindChanged( "OWN.txt" ) );

	const editAnswer_t done = test.session.Finish();
	CHECK_EQ( done.result->Find( "files" )->GetArray().size(), 2 );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n1\n2\n" );
	CHECK_EQ( test.folder.Read( "test/game.txt" ).c_str(), "game\n2\n" );
}

TEST( documents, atomicFailure ) {
	idTestSession test( EDIT_SAVE_AT_END );

	CHECK( test.Append( "1\n", { "own.txt" } ).result.has_value() );
	CHECK_EQ( CodeOf( test.session.Run( "test.write", idJson::Object() ) ),
		EDIT_NOT_SUPPORTED );
	CHECK_EQ( CodeOf( test.session.Finish() ), EDIT_BATCH_FAILED );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );
}

/*
==============================================================================

    A session that saves by hand, as an editor does

==============================================================================
*/

static editCall_t AppendCall( const char *text, const char *path ) {
	return { "test.append",
		idJson::Object( { { "text", text },
			{ "paths", idJson::Array( { idJson( path ) } ) } } ) };
}

TEST( documents, byHand ) {
	idTestSession test( EDIT_SAVE_BY_HAND );

	CHECK( test.Append( "a\n", { "own.txt" } ).result.has_value() );
	CHECK( test.Append( "b\n", { "own.txt" } ).result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );

	const editAnswer_t saved = test.session.Save();
	CHECK_EQ( saved.result->Find( "files" )->GetArray().size(), 1 );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\na\nb\n" );

	// undo goes back behind a save
	CHECK( test.session.History().Undo().has_value() );
	CHECK_EQ( test.session.Documents().ChangedPaths().size(), 1 );
	CHECK( test.session.Save().result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\na\n" );
}

TEST( documents, severalAreOneStep ) {
	idTestSession test( EDIT_SAVE_EACH );

	const std::vector<editCall_t> calls = { AppendCall( "a\n", "own.txt" ),
		AppendCall( "b\n", "own.txt" ) };
	const editAnswer_t            answer = test.session.RunAll( "both", calls );
	CHECK_EQ( answer.result->Find( "results" )->GetArray().size(), 2 );
	CHECK_EQ( answer.result->Find( "files" )->GetArray().size(), 1 );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\na\nb\n" );
	CHECK_EQ( test.session.History().Steps().size(), 1 );
	CHECK_EQ( test.session.History().Steps()[0].name.c_str(), "both" );

	// all or nothing
	const std::vector<editCall_t> bad = { AppendCall( "c\n", "own.txt" ),
		AppendCall( "fail", "own.txt" ) };
	CHECK_EQ( CodeOf( test.session.RunAll( "both", bad ) ), EDIT_NOT_FOUND );
	CHECK_EQ( test.Text( "own.txt" ).c_str(), "own\na\nb\n" );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\na\nb\n" );
}

TEST( documents, gesture ) {
	idTestSession test( EDIT_SAVE_BY_HAND );
	const auto    call = []( const char *text ) {
        return std::vector<editCall_t>{ AppendCall( text, "own.txt" ) };
	};

	{
		idEditGesture drag( test.session, "drag" );
		CHECK( drag.Try( call( "1\n" ) ).result.has_value() );
		CHECK( drag.Try( call( "2\n" ) ).result.has_value() );
		CHECK_EQ( test.Text( "own.txt" ).c_str(), "own\n2\n" );
		drag.Commit();
	}
	CHECK_EQ( test.session.History().Steps().size(), 1 );
	CHECK_EQ( test.session.History().Steps()[0].name.c_str(), "drag" );

	// one that fails, and one that is given up
	{
		idEditGesture drag( test.session, "drag" );
		CHECK( drag.Try( call( "3\n" ) ).result.has_value() );
		CHECK( !drag.Try( call( "fail" ) ).result.has_value() );
		CHECK_EQ( test.Text( "own.txt" ).c_str(), "own\n2\n" );
		CHECK( drag.Try( call( "4\n" ) ).result.has_value() );
	}
	CHECK_EQ( test.Text( "own.txt" ).c_str(), "own\n2\n" );
	CHECK_EQ( test.session.History().Steps().size(), 1 );
}

TEST( documents, theirsAndOurs ) {
	idTestSession    test( EDIT_SAVE_BY_HAND );
	idEditDocuments &documents = test.session.Documents();

	CHECK( test.Append( "mine\n", { "own.txt" } ).result.has_value() );
	documents.Hold( "own.txt" );
	const idEditDocument *held = *documents.Open( "own.txt" );
	CHECK( !documents.IsStale( "own.txt" ) );

	test.folder.Write( "test/own.txt", "own\ntheirs\n" );
	CHECK( documents.IsStale( "own.txt" ) );
	CHECK_EQ( CodeOf( test.session.Save() ), EDIT_CHANGED_ON_DISK );

	CHECK( documents.TakeTheirs( "own.txt" ).has_value() );
	CHECK_EQ( held->Text().Bytes().c_str(), "own\ntheirs\n" );
	CHECK( !documents.IsStale( "own.txt" ) );
	CHECK( documents.ChangedPaths().empty() );

	// ours is one undo away, and may be saved now
	CHECK( test.session.History().Undo().has_value() );
	CHECK_EQ( held->Text().Bytes().c_str(), "own\nmine\n" );
	CHECK( test.session.Save().result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\nmine\n" );

	// the other way: ours goes over theirs
	CHECK( test.Append( "more\n", { "own.txt" } ).result.has_value() );
	test.folder.Write( "test/own.txt", "theirs\n" );
	CHECK( documents.KeepOurs( "own.txt" ).has_value() );
	CHECK( test.session.Save().result.has_value() );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\nmine\nmore\n" );

	// one that is held stays the same object
	test.folder.Write( "test/own.txt", "theirs\n" );
	CHECK( *documents.Open( "own.txt" ) == held );
	documents.Release( "own.txt" );
	CHECK_EQ( test.Text( "own.txt" ).c_str(), "theirs\n" );
}

TEST( documents, recovery ) {
	idTestSession  test( EDIT_SAVE_BY_HAND );
	idEditRecovery ours( test.session );
	const char    *COPY = ".sk4/unsaved/own.txt";

	CHECK( ours.Found().empty() );
	CHECK( test.Append( "x\n", { "own.txt", "new.txt" } ).result.has_value() );
	CHECK( ours.Write().has_value() );
	CHECK_EQ( test.folder.Read( COPY ).c_str(), "own\nx\n" );
	CHECK_EQ( test.folder.Read( "test/own.txt" ).c_str(), "own\n" );

	// the next session, after a crash
	const auto next = [&]( const auto &function ) {
		idEditSession session(
			Table(), test.engine, test.session.GetSettings() );
		idEditRecovery recovery( session );
		CHECK_EQ( recovery.Found().size(), 2 );
		function( session, recovery );
	};
	next( [&]( idEditSession &session, idEditRecovery &recovery ) {
		for ( const editUnsaved_t &unsaved : recovery.Found() ) {
			CHECK( recovery.Fits( unsaved ).value_or( false ) );
		}
		// nothing goes until somebody has decided
		CHECK( recovery.Write().has_value() );
		CHECK( !test.folder.Read( COPY ).empty() );

		CHECK( recovery.Restore().has_value() );
		CHECK_EQ( session.Documents().ChangedPaths().size(), 2 );
		CHECK_EQ( session.History().Steps().size(), 1 );
	} );

	const std::string index = test.folder.Read( ".sk4/unsaved/index.json" );

	// somebody has changed the file since
	test.folder.Write( "test/own.txt", "theirs\n" );
	next( [&]( idEditSession &, idEditRecovery &recovery ) {
		CHECK( !recovery.Fits( recovery.Found()[0] ).value_or( true ) );
		CHECK( recovery.Fits( recovery.Found()[1] ).value_or( false ) );
	} );

	// what is saved needs no copy
	test.folder.Write( "test/own.txt", "own\n" );
	CHECK( test.session.Save().result.has_value() );
	CHECK( ours.Write().has_value() );
	CHECK( test.folder.Read( COPY ).empty() );
	CHECK( idEditRecovery( test.session ).Found().empty() );

	// and neither what was taken back
	test.folder.Write( COPY, "own\nx\n" );
	test.folder.Write( ".sk4/unsaved/new.txt", "x\n" );
	test.folder.Write( ".sk4/unsaved/index.json", index.c_str() );
	next( [&]( idEditSession &session, idEditRecovery &recovery ) {
		CHECK( recovery.Restore().has_value() );
		CHECK( session.Save().result.has_value() );
		CHECK( recovery.Write().has_value() );
		CHECK( test.folder.Read( COPY ).empty() );
	} );
}
