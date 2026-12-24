#include "../../edit/precompiled.h"

#include "../../edit/EditText.h"
#include "../Test.h"
#include "TestFolder.h"

/*
==============================================================================

    Text of a document, and its file

==============================================================================
*/

namespace fs = std::filesystem;

static void WriteBytes( const std::string &path, const std::string &bytes ) {
	std::ofstream( path, std::ios::binary ) << bytes;
}

static std::string ReadBytes( const std::string &path ) {
	std::ifstream file( path, std::ios::binary );
	return { std::istreambuf_iterator<char>( file ), {} };
}

TEST( text, Places ) {
	const idEditText text( "one\n\ttwo\n" );

	CHECK_EQ( text.PlaceOf( 0 ).line, 1 );
	CHECK_EQ( text.PlaceOf( 0 ).column, 1 );
	CHECK_EQ( text.PlaceOf( 5 ).line, 2 );
	CHECK_EQ( text.PlaceOf( 5 ).column, 2 );
	CHECK_EQ( text.PlaceOf( 9 ).line, 3 );

	CHECK( text.LineEnd() == "\n" );
	CHECK( idEditText( "one\r\ntwo" ).LineEnd() == "\r\n" );
	CHECK( idEditText( "one" ).LineEnd() == "\n" );
	CHECK( idEditText( "\n" ).LineEnd() == "\n" );
}

TEST( text, Replace ) {
	const std::string before = "one two three";
	const editHunks_t hunks = { { 0, "one", "1" }, { 4, "", "and " },
		{ 8, "three", "" } };

	idEditText text( before );
	text.Replace( hunks );
	CHECK( text.Bytes() == "1 and two " );

	text.Replace( idEditText::Inverse( hunks ) );
	CHECK( text.Bytes() == before );
}

/*
================
RandomChange

Hunks anywhere in a text, some of them empty, some touching
================
*/
static editHunks_t RandomChange( const std::string &text, idRandom &random ) {
	editHunks_t hunks;
	size_t      offset = random.RandomInt( 6 );

	while ( offset <= text.size() && random.RandomInt( 4 ) ) {
		const size_t removed =
			std::min<size_t>( random.RandomInt( 5 ), text.size() - offset );
		std::string inserted;

		for ( int i = random.RandomInt( 5 ); i > 0; i-- ) {
			inserted += static_cast<char>( 'a' + random.RandomInt( 26 ) );
		}
		hunks.push_back( { offset, text.substr( offset, removed ), inserted } );
		offset += removed + 1 + random.RandomInt( 6 );
	}
	return hunks;
}

// one change that does what two did
TEST( text, Combine ) {
	idRandom random( 7 );

	for ( int i = 0; i < 20000; i++ ) {
		const std::string start = "0123456789ABCDEFGHIJ";
		idEditText        text( start );

		const editHunks_t first = RandomChange( text.Bytes(), random );
		text.Replace( first );
		const editHunks_t second = RandomChange( text.Bytes(), random );
		text.Replace( second );

		const editHunks_t both = idEditText::Combine( first, second );
		idEditText        again( start );
		again.Replace( both );
		CHECK( again.Bytes() == text.Bytes() );

		again.Replace( idEditText::Inverse( both ) );
		CHECK( again.Bytes() == start );

		// and undoing right away leaves nothing behind
		CHECK( idEditText::Combine( first, idEditText::Inverse( first ) )
				.empty() );
	}
}

TEST( text, LoadAndSave ) {
	const idTestFolder folder( "edit-text" );
	const std::string  path = folder.File( "a.map" );
	const std::string  bytes( "caf\xe9\r\n\0\n x", 11 );

	WriteBytes( path, bytes );
	editResult_t<idEditText> text = idEditText::Load( path );
	CHECK( text.has_value() );
	if ( !text ) {
		return;
	}
	CHECK( text->Bytes() == bytes );
	CHECK( !text->IsModified() );

	text->Replace( { { 0, "c", "C" } } );
	CHECK( text->IsModified() );
	CHECK( text->Save().has_value() );
	CHECK( !text->IsModified() );
	CHECK( ReadBytes( path ) == "C" + bytes.substr( 1 ) );

	text->Replace( { { 0, "C", "c" } } );
	CHECK( text->Save().has_value() );
	CHECK( ReadBytes( path ) == bytes );

	// no temporary file stays
	CHECK_EQ( folder.NumFiles(), 1 );
}

// what somebody else wrote is not overwritten, whatever the clock says
TEST( text, ChangedOnDisk ) {
	const idTestFolder folder( "edit-changed" );
	const std::string  path = folder.File( "a.map" );

	WriteBytes( path, "one" );
	editResult_t<idEditText> text = idEditText::Load( path );
	CHECK( text.has_value() );
	if ( !text ) {
		return;
	}
	text->Replace( { { 0, "one", "mine" } } );

	WriteBytes( path, "two" );
	editResult_t<void> saved = text->Save();
	CHECK( !saved && saved.error().code == EDIT_CHANGED_ON_DISK );
	CHECK( !saved && saved.error().file == path );
	CHECK( ReadBytes( path ) == "two" );

	fs::remove( path );
	CHECK( !text->Save() );
	CHECK( !fs::exists( path ) );

	// the same bytes written again are no conflict
	WriteBytes( path, "one" );
	CHECK( text->Save().has_value() );
	CHECK( ReadBytes( path ) == "mine" );
}

TEST( text, SaveAs ) {
	const idTestFolder folder( "edit-save-as" );
	const std::string  first = folder.File( "a.map" );
	const std::string  second = folder.File( "b.map" );

	idEditText text( "new" );
	CHECK( text.Save().error().code == EDIT_INVALID_PARAMETER );
	CHECK( text.SaveAs( first, false ).has_value() );
	CHECK( text.Path() == first );

	WriteBytes( second, "old" );
	CHECK( text.SaveAs( second, false ).error().code == EDIT_ALREADY_EXISTS );
	CHECK( ReadBytes( second ) == "old" );
	CHECK( text.Path() == first );
	CHECK( text.SaveAs( second, true ).has_value() );
	CHECK( ReadBytes( second ) == "new" );

	CHECK( text.SaveAs( folder.File( "none/c.map" ), false ).error().code
		== EDIT_FILE_ERROR );
	CHECK( idEditText::Load( folder.File( "c.map" ) ).error().code
		== EDIT_NOT_FOUND );
	CHECK( idEditText::Load( folder.path.string() ).error().code
		== EDIT_FILE_ERROR );
	CHECK_EQ( folder.NumFiles(), 2 );
}
