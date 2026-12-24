#include "../../edit/precompiled.h"

#include "../../edit/EditDocument.h"
#include "../../edit/EditHistory.h"
#include "../Test.h"

/*
==============================================================================

    History of documents

==============================================================================
*/

// plain text, damaged if there is a '!' in it
class idTestDocument final : public idEditDocument {
public:
	explicit idTestDocument( const char *start ) { text = idEditText( start ); }

	std::string Bytes() const { return text.Bytes(); }

	editResult_t<void> Append( const char *more ) {
		return Change( { { text.Bytes().size(), "", more } } );
	}

protected:
	editResult_t<void> Parse( const editHunks_t & ) override {
		const size_t damage = text.Bytes().find( '!' );

		if ( damage != std::string::npos ) {
			return ErrorAt( damage, EDIT_INVALID_FILE, "damaged" );
		}
		return {};
	}
};

TEST( history, UndoRedo ) {
	idEditHistory  history;
	idTestDocument a( "a" );

	history.Attach( a );
	CHECK( history.Undo().error().code == EDIT_NOTHING_TO_UNDO );

	// a change is a step, wherever it comes from
	CHECK( a.Append( "1" ).has_value() );
	{
		idEditStep step( history, "two", "agent" );
		CHECK( a.Append( "2" ).has_value() );
		CHECK( a.Append( "3" ).has_value() );
		CHECK( history.Undo().error().code == EDIT_STEP_BLOCKED );
		step.Commit();
	}
	CHECK_EQ( history.Steps().size(), 2 );
	CHECK( history.Steps()[1].name == "two" );
	CHECK( history.Steps()[1].author == "agent" );
	CHECK_EQ( history.Steps()[1].changes[0].hunks.size(), 1 );

	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "a1" );
	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "a" );
	CHECK( !history.Undo() );

	CHECK( history.Redo().has_value() );
	CHECK( history.Redo().has_value() );
	CHECK( a.Bytes() == "a123" );
	CHECK( history.Redo().error().code == EDIT_NOTHING_TO_UNDO );

	// a new change ends the redo, one that changes nothing doesn't
	CHECK( history.Undo().has_value() );
	CHECK( a.Append( "" ).has_value() );
	{
		const idEditStep step( history, "canceled", "agent" );
		CHECK( a.Append( "4" ).has_value() );
	}
	CHECK( a.Bytes() == "a1" );
	CHECK( history.Redo().has_value() );
	CHECK( a.Bytes() == "a123" );
	CHECK( history.Undo().has_value() );
	CHECK( a.Append( "4" ).has_value() );
	CHECK( !history.Redo() );
	CHECK( a.Bytes() == "a14" );
}

TEST( history, Damage ) {
	idEditHistory  history;
	idTestDocument a( "a\nb" );

	history.Attach( a );
	const editResult_t<void> changed = a.Append( "\nc!" );
	CHECK( !changed && changed.error().line == 3 );
	CHECK( !changed && changed.error().column == 2 );
	CHECK( a.Bytes() == "a\nb" );
	CHECK( history.Steps().empty() );
}

TEST( history, Groups ) {
	idEditHistory  history;
	idTestDocument a( "a" );

	history.Attach( a );
	{
		idEditStep group( history, "group", "user" );
		{
			idEditStep step( history, "inner", "user" );
			CHECK( a.Append( "1" ).has_value() );
			step.Commit();
		}
		{
			// fails, and the rest of the group stays
			const idEditStep step( history, "inner", "user" );
			CHECK( a.Append( "2" ).has_value() );
		}
		CHECK( a.Append( "3" ).has_value() );
		group.Commit();
	}
	CHECK( a.Bytes() == "a13" );
	CHECK_EQ( history.Steps().size(), 1 );
	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "a" );
}

TEST( history, Merge ) {
	idEditHistory  history;
	idTestDocument a( "x=0;" );

	history.Attach( a );
	const auto drag = [&]( const char *value, const char *key ) {
		const std::string bytes = a.Bytes();
		idEditStep        step( history, "move", "user", key );

		CHECK( a.Change( { { 2, bytes.substr( 2, bytes.size() - 3 ), value } } )
				.has_value() );
		step.Commit();
	};

	drag( "1", "drag 1" );
	drag( "20", "drag 1" );
	drag( "300", "drag 1" );
	CHECK_EQ( history.Steps().size(), 1 );
	CHECK_EQ( history.Steps()[0].changes[0].hunks.size(), 1 );
	CHECK( history.Steps()[0].changes[0].hunks[0].removed == "0" );
	drag( "4", "drag 2" );
	CHECK_EQ( history.Steps().size(), 2 );

	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "x=300;" );
	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "x=0;" );

	// a drag back to where it started was none
	drag( "1", "drag 3" );
	drag( "0", "drag 3" );
	CHECK( history.Steps().empty() );
}

TEST( history, Documents ) {
	idEditHistory  history;
	idTestDocument a( "a" ), b( "b" ), c( "c" );

	history.Attach( a );
	history.Attach( b );
	history.Attach( c );

	{
		idEditStep step( history, "both", "agent" );
		CHECK( a.Append( "1" ).has_value() );
		CHECK( b.Append( "1" ).has_value() );
		step.Commit();
	}
	CHECK( b.Append( "2" ).has_value() );
	CHECK( c.Append( "3" ).has_value() );

	// c doesn't care, but b would break
	CHECK( history.Undo( &a ).error().code == EDIT_STEP_BLOCKED );
	CHECK( history.Undo( &b ).has_value() );
	CHECK( history.Undo( &a ).has_value() );
	CHECK( a.Bytes() == "a" && b.Bytes() == "b" && c.Bytes() == "c3" );
	CHECK( history.Undo( &a ).error().code == EDIT_NOTHING_TO_UNDO );

	// the second step of b needs the first one
	CHECK( history.Redo( &b ).has_value() );
	CHECK( a.Bytes() == "a1" && b.Bytes() == "b1" );
	CHECK( history.Undo( &a ).has_value() );

	// what was undone in both is over, and what came after it in b
	CHECK( a.Append( "4" ).has_value() );
	CHECK( !history.Redo() );
	CHECK( history.Undo( &c ).has_value() );
	CHECK( c.Bytes() == "c" );
}

TEST( history, ClosedDocument ) {
	idEditHistory  history;
	idTestDocument a( "a" );

	history.Attach( a );
	{
		idTestDocument b( "b" );
		history.Attach( b );

		idEditStep step( history, "both", "agent" );
		CHECK( a.Append( "1" ).has_value() );
		CHECK( b.Append( "1" ).has_value() );
		step.Commit();
		CHECK( b.Append( "2" ).has_value() );
	}
	CHECK_EQ( history.Steps().size(), 1 );
	CHECK( history.Undo().has_value() );
	CHECK( a.Bytes() == "a" );
}

// follows a document with what it is told, and has to end up with the same
class idTestFollower final : public idEditListener {
public:
	explicit idTestFollower( const std::string &start ) : text( start ) {}

	void DocumentChanged(
		const idEditDocument &, const editHunks_t &hunks ) override {
		text.Replace( hunks );
	}

	idEditText text;
};

TEST( history, Listener ) {
	idEditHistory  history;
	idTestDocument a( "a" );
	idTestFollower follower( a.Bytes() );

	history.Attach( a );
	history.AddListener( follower );
	CHECK( a.Append( "1" ).has_value() );
	{
		const idEditStep canceled( history, "canceled", "user" );
		CHECK( a.Append( "2" ).has_value() );
		CHECK( follower.text.Bytes() == "a12" );
	}
	CHECK( follower.text.Bytes() == "a1" );
	CHECK( history.Undo().has_value() );
	CHECK( follower.text.Bytes() == "a" );

	history.RemoveListener( follower );
	CHECK( history.Redo().has_value() );
	CHECK( follower.text.Bytes() == "a" );
}
