#include "../../idlib/precompiled.h"

#include <climits>
#include <cstdio>
#include <string>

#include "Golden.h"

/*
==============================================================================

    What the user types: commands, variables, keys, the console and its edit
    line

==============================================================================
*/

/*
================
Record_f

A command that remembers how it was called
================
*/
static idStr record;

static void Record_f( const idCmdArgs &args ) {
	record += va( "[%s]", args.Args() );
}

/*
================
Run

What "record" got from the text
================
*/
static idStr Run( const char *text ) {
	record.Clear();
	cmdSystem->AddCommand( "record", Record_f, CMD_FL_SYSTEM, "a test" );
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, text );
	cmdSystem->ExecuteCommandBuffer();
	cmdSystem->RemoveCommand( "record" );
	return record;
}

TEST( console, CommandLines ) {
	CHECK(
		Run( "record 1; record 2\nrecord 3\r\nrecord 4\n" ) == "[1][2][3][4]" );
	CHECK( Run( "record \"a;b\"; record c\n" ) == "[a;b][c]" );
	CHECK( Run( "RECORD case\n" ) == "[case]" );

	// a line break ends a quote that is still open
	CHECK( Run( "record \"a\nrecord b\n" ).Find( "[b]" ) > 0 );
}

TEST( console, CommandBufferIsFull ) {
	std::string text( 0x10000 - 2, ' ' );
	text[0] = '\n';

	// with its line break this takes the whole buffer, and one byte more
	// ends the string
	cmdSystem->BufferCommandText( CMD_EXEC_INSERT, text.c_str() );
	cmdSystem->BufferCommandText( CMD_EXEC_INSERT, "  " );
	cmdSystem->ExecuteCommandBuffer();

	text += "   ";
	cmdSystem->BufferCommandText( CMD_EXEC_INSERT, text.c_str() );
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, text.c_str() );
	CHECK( Run( "record works\n" ) == "[works]" );
}

TEST( console, CommandMarker ) {
	// the engine puts this into the buffer for a command it has already
	// tokenized, there is none
	CHECK( Run( "_execTokenized\nrecord works\n" ) == "[works]" );
}

TEST( console, CommandWait ) {
	CHECK( Run( "wait 0; record 1; wait -5; record 2\n" ) == "[1][2]" );

	CHECK( Run( "record 1; wait; record 2\n" ) == "[1]" );
	CHECK( Run( "\n" ) == "[2]" );
}

TEST( console, CommandRemovesItself ) {
	cmdSystem->AddCommand(
		"removeMe",
		[]( const idCmdArgs &args ) {
			cmdSystem->RemoveCommand( "removeMe" );
			record += "gone";
		},
		CMD_FL_SYSTEM, "a test" );

	CHECK( Run( "removeMe\n" ) == "gone" );
	CHECK( Run( "removeMe\n" ) == "" );
}

TEST( console, CvarTypes ) {
	static idCVar number( "test_int", "5", CVAR_INTEGER, "", 0, 10 );
	static idCVar real( "test_float", "0.5", CVAR_FLOAT, "", -1.0f, 1.0f );
	static idCVar flag( "test_bool", "0", CVAR_BOOL, "" );

	cvarSystem->Register( &number );
	cvarSystem->Register( &real );
	cvarSystem->Register( &flag );

	number.SetString( "3.7" );
	CHECK( number.GetInteger() == 3 );
	CHECK( idStr( number.GetString() ) == "3" );
	number.SetString( "99" );
	CHECK( number.GetInteger() == 10 );
	number.SetString( "words" );
	CHECK( number.GetInteger() == 0 );

	real.SetString( "0.250" );
	CHECK( real.GetFloat() == 0.25f );
	CHECK( idStr( real.GetString() ) == "0.250" );
	real.SetString( "-5" );
	CHECK( real.GetFloat() == -1.0f );

	flag.SetString( "7" );
	CHECK( flag.GetBool() );
	CHECK( idStr( flag.GetString() ) == "1" );

	idGolden::Command( "reset test_int\n" );
	CHECK( number.GetInteger() == 5 );
}

TEST( console, CvarOutOfRange ) {
	// no int has these
	cvarSystem->SetCVarString( "test_big", "1e30" );
	CHECK( cvarSystem->GetCVarInteger( "test_big" ) == INT_MAX );
	cvarSystem->SetCVarString( "test_big", "-1e30" );
	CHECK( cvarSystem->GetCVarInteger( "test_big" ) == INT_MIN );
	cvarSystem->SetCVarString( "test_big", "nan" );
	CHECK( cvarSystem->GetCVarInteger( "test_big" ) == 0 );
}

TEST( console, CvarCommands ) {
	idGolden::Command( "set test_new a b  c\n" );
	CHECK( idStr( cvarSystem->GetCVarString( "test_new" ) ) == "a b c" );

	idGolden::Command( "toggle test_new x y z\n" );
	CHECK( idStr( cvarSystem->GetCVarString( "test_new" ) ) == "x" );
	idGolden::Command( "toggle TEST_new x y z\n" );
	CHECK( idStr( cvarSystem->GetCVarString( "test_new" ) ) == "y" );

	// this made a variable without a name
	idGolden::Command( "set\n" );
	CHECK( cvarSystem->Find( "" ) == nullptr );

	// a read only variable stays what it is
	const idStr version = cvarSystem->GetCVarString( "si_version" );
	idGolden::Command( "si_version changed\n" );
	CHECK( version == cvarSystem->GetCVarString( "si_version" ) );
}

TEST( console, CvarList ) {
	// a word longer than the column
	const std::string word( 200, 'x' );
	const idStr       description = va( "one two, %s end", word.c_str() );
	static idCVar     wide( "test_wide", "1", CVAR_INTEGER | CVAR_ARCHIVE,
			description.c_str(), 0, 3 );
	cvarSystem->Register( &wide );

	const auto list = []( const char *option ) {
		idGolden::BeginLog();
		idGolden::Command( va( "listCvars %s test_wide\n", option ) );
		return idGolden::EndLog();
	};

	CHECK( list( "" ).Find( "^7\"1\"" ) >= 0 );
	CHECK( list( "-type" ).Find( "^2int ^7[0, 3]" ) >= 0 );
	CHECK( list( "-flags" ).Find( "AR" ) >= 0 );

	const idStr text = list( "-help" );
	CHECK( text.Find( "one two,\n" ) >= 0 );
	CHECK( text.Find( "end\n" ) >= 0 );
}

TEST( console, Bindings ) {
	idGolden::Command( "bind F9 \"echo a\"\n" );
	idGolden::Command( "bind 0xe9 test\n" );
	CHECK( idStr( idKeyInput::GetBinding( K_F9 ) ) == "echo a" );
	CHECK( idStr( idKeyInput::GetBinding( 0xe9 ) ) == "test" );

	// a menu or a config can name any key
	idGolden::Command( "bindunbindtwo 100000 test\n" );
	idGolden::Command( "bindunbindtwo -7 test\n" );
	CHECK( !idKeyInput::IsDown( 100000 ) );
	CHECK( idStr( idKeyInput::GetBinding( -7 ) ) == "" );

	// longer than any binding can be
	const std::string text( 1500, 'x' );
	idGolden::Command( va( "bind F9 %s\n", text.c_str() ) );
	CHECK( idStr( idKeyInput::GetBinding( K_F9 ) ) == text.c_str() );

	idGolden::Command( "unbind F9\n" );
	idGolden::Command( "unbind 0xe9\n" );
}

TEST( console, UserCommandNames ) {
	const int num = usercmdGen->GetNumUserCommands();

	for ( int i = 0; i < num; i++ ) {
		CHECK( usercmdGen->GetUserCommandName( i ) != nullptr );
	}
	CHECK( idStr( usercmdGen->GetUserCommandName( num - 1 ) ) == "_impulse63" );
}

/*
================
Type
================
*/
static void Type( idEditField &field, const char *text ) {
	for ( ; *text; text++ ) {
		field.CharEvent( (unsigned char)*text );
	}
}

TEST( console, EditField ) {
	constexpr int CTRL_A = 1;
	constexpr int CTRL_H = 8;

	idEditField field;
	field.SetWidthInChars( 10 );

	// Latin-1
	Type( field, "caf\xe9" );
	CHECK( idStr( field.GetBuffer() ) == "caf\xe9" );
	field.CharEvent( 0x20ac );
	CHECK( idStr( field.GetBuffer() ) == "caf\xe9" );

	field.CharEvent( CTRL_A );
	Type( field, "un " );
	CHECK( idStr( field.GetBuffer() ) == "un caf\xe9" );
	field.CharEvent( CTRL_H );
	CHECK( idStr( field.GetBuffer() ) == "uncaf\xe9" );
	CHECK( field.GetCursor() == 2 );

	idKeyInput::SetOverstrikeMode( true );
	Type( field, "k" );
	idKeyInput::SetOverstrikeMode( false );
	CHECK( idStr( field.GetBuffer() ) == "unkaf\xe9" );

	// more than it can hold
	Type( field, std::string( 2 * MAX_EDIT_LINE, 'x' ).c_str() );
	CHECK( strlen( field.GetBuffer() ) == MAX_EDIT_LINE - 1 );
}

TEST( console, EditFieldCompletes ) {
	idEditField field;

	field.SetBuffer( "listDictV" );
	field.AutoComplete();
	CHECK( idStr( field.GetBuffer() ) == "listDictValues " );
}

/*
================
Dump

The end of the console text
================
*/
static idStr Dump( const char *print ) {
	idGolden::Command( "clear\n" );
	common->Printf( "%s", print );
	idGolden::Command( "conDump console_test\n" );
	return idGolden::ReadFile( "console_test.txt" );
}

TEST( console, Print ) {
	CHECK( Dump( "\na\tb^1c\n" ).Find( "a   bc\r\n" ) == 0 );

	// not a space, though a signed char says so
	CHECK( Dump( "\n\xe9t\xe9\n" ).Find( "\xe9t\xe9\r\n" ) == 0 );

	// a word moves to the next line, a longer one than the line can't
	const std::string start( 70, 'x' );
	CHECK( Dump( va( "\n%s wrapped\n", start.c_str() ) )
			   .Find( va( "%s\r\nwrapped\r\n", start.c_str() ) )
		>= 0 );

	const std::string word( 100, 'y' );
	CHECK( Dump( va( "\n%s\n", word.c_str() ) )
			   .Find( va( "%s\r\n%s\r\n", word.substr( 0, 78 ).c_str(),
				   word.substr( 78 ).c_str() ) )
		>= 0 );
}
