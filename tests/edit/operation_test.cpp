// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditGameCheck.h"
#include "../../edit/EditSession.h"
#include "../../edit/Operations.h"
#include "../Test.h"

/*
==============================================================================

    An operation with a parameter of every type, which answers with what it
    got, and others that fail in every way

==============================================================================
*/

static editResult_t<idJson> Echo( idEditSession &, const idEditParms &parms ) {
	idJson result = idJson::Object( {
		{ "text", parms.GetString( "text" ) },
		{ "number", parms.GetNumber( "number" ) },
		{ "side", parms.GetString( "side" ) },
	} );

	if ( parms.Has( "flag" ) ) {
		result.Set( "flag", parms.GetBool( "flag" ) );
	}
	if ( parms.Has( "origin" ) ) {
		result.Set( "origin", parms.GetVector( "origin" ) );
	}
	if ( parms.Has( "path" ) ) {
		result.Set(
			"path", idJson::FromUTF8( parms.GetPath( "path" ).string() ) );
	}
	if ( parms.Has( "whole" ) ) {
		result.Set( "whole", parms.GetInteger( "whole" ) );
	}
	if ( parms.Has( "keys" ) ) {
		for ( const auto &[key, value] : parms.GetKeys( "keys" ) ) {
			result.Set( "key " + key, value );
		}
	}
	if ( parms.Has( "names" ) ) {
		result.Set( "count", parms.GetStrings( "names" ).size() );
	}
	return result;
}

static editResult_t<idJson> Fail( idEditSession &, const idEditParms & ) {
	return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
		.message = "gone",
		.file = "maps/a.map",
		.line = 12,
		.hint = "look",
		.details = idJson::Object( { { "name", "a" } } ) } );
}

static editResult_t<idJson> EngineError(
	idEditSession &, const idEditParms & ) {
	throw idException( "file maps/a.map, line 3: bad token\n" );
}

static editResult_t<idJson> FatalError( idEditSession &, const idEditParms & ) {
	throw idEditFatalException( "out of everything" );
}

static editResult_t<idJson> Warn(
	idEditSession &session, const idEditParms & ) {
	session.AddWarning( "mine" );
	return idJson::Object();
}

static idEditOperationTable TestTable() {
	idEditOperationTable table;

	table.Add( {
		.name = "test.echo",
		.help = "Echo.",
		.parms = {
			{ .name = "text", .help = "a text", .required = true,
				.positional = true },
			{ .name = "number", .help = "", .type = EDIT_NUMBER,
				.defaultValue = 7 },
			{ .name = "flag", .help = "", .type = EDIT_BOOL },
			{ .name = "origin", .help = "", .type = EDIT_VECTOR },
			{ .name = "path", .help = "", .type = EDIT_PATH },
			{ .name = "side", .help = "", .type = EDIT_ENUM,
				.defaultValue = "left", .values = { "left", "right" } },
			{ .name = "names", .help = "", .type = EDIT_LIST },
			{ .name = "whole", .help = "", .type = EDIT_INTEGER },
			{ .name = "keys", .help = "", .type = EDIT_KEYS },
		},
		.function = Echo,
	} );
	table.Add( { .name = "test.fail", .help = "", .function = Fail } );
	table.Add( { .name = "test.error", .help = "", .function = EngineError } );
	table.Add( { .name = "test.fatal", .help = "", .function = FatalError } );
	table.Add( { .name = "test.warn", .help = "", .function = Warn } );
	table.Add( { .name = "test.files",
		.help = "",
		.needs = EDIT_NEEDS_FILES,
		.function = Warn } );
	return table;
}

class idTestEngine final : public idEditEngine {
public:
	std::expected<void, editError_t> Start(
		editNeeds_t needs, const editVariables_t &variables ) override {
		started = needs;
		return {};
	}

	std::vector<std::string> TakeWarnings() override {
		return std::exchange( warnings, {} );
	}

	editNeeds_t              started = EDIT_NEEDS_NOTHING;
	std::vector<std::string> warnings;
};

// the answer of an operation as JSON, without a project or data
static std::string Run( const char *name, const char *parms = "{}" ) {
	static const idEditOperationTable table = TestTable();

	idTestEngine  engine;
	idEditSession session( table, engine, {} );
	return session.Run( name, *idJson::Parse( parms ) ).ToJson().Write();
}

// the message for parameters that have to be refused
static std::string Refused( const char *parms ) {
	const auto    table = TestTable();
	idTestEngine  engine;
	idEditSession session( table, engine, {} );
	const auto    answer = session.Run( "test.echo", *idJson::Parse( parms ) );

	if ( answer.result ) {
		idTest::Fail( __FILE__, __LINE__, parms );
		return "";
	}
	CHECK_EQ( answer.result.error().code, EDIT_INVALID_PARAMETER );
	return answer.result.error().message;
}

TEST( operation, parameters ) {
	CHECK_EQ( Run( "test.echo", R"({ "text": "a" })" ).c_str(),
		R"({"ok":true,"result":{"text":"a","number":7,"side":"left"},)"
		R"("warnings":[]})" );

	CHECK_EQ( Run( "test.echo", R"({ "names": ["x", "y"], "side": "right",
			"path": "/\u0457", "origin": [0.1, 2, -3], "flag": false,
			"number": 1.5, "text": "caf\u00e9" })" )
				  .c_str(),
		"{\"ok\":true,\"result\":{\"text\":\"caf\xc3\xa9\",\"number\":1.5,"
		"\"side\":\"right\",\"flag\":false,\"origin\":[0.1,2,-3],"
		"\"path\":\"/\xd1\x97\",\"count\":2},\"warnings\":[]}" );
}

TEST( operation, keys ) {
	CHECK_EQ( Run( "test.echo", R"({ "text": "a", "whole": -3,
			"keys": { "origin": "0 0 64", "b": "" } })" )
				  .c_str(),
		R"({"ok":true,"result":{"text":"a","number":7,"side":"left",)"
		R"("whole":-3,"key origin":"0 0 64","key b":""},"warnings":[]})" );

	CHECK_EQ( Refused( R"({ "text": "a", "keys": ["b"] })" ).c_str(),
		"\"keys\" has to be an object, not array" );
	CHECK_EQ( Refused( R"({ "text": "a", "keys": { "health": 5 } })" ).c_str(),
		"\"keys\" has a key \"health\" that has to be a string, not number" );
	CHECK( Refused( R"({ "text": "a", "keys": { "\u0457": "" } })" )
			.contains( "Latin-1" ) );

	for ( const char *number : { "1.5", "1e10", "\"1\"" } ) {
		CHECK( Refused( va( R"({ "text": "a", "whole": %s })", number ) )
				.contains( "has to be a whole number, not " ) );
	}

	const idJson json = TestTable().Find( "test.echo" )->Describe();
	CHECK_EQ( json.Find( "parameters" )
				  ->Find( "properties" )
				  ->Find( "keys" )
				  ->Write()
				  .c_str(),
		R"({"type":"object","additionalProperties":{"type":"string"},)"
		R"("description":""})" );
}

TEST( operation, wrongParameters ) {
	CHECK_EQ( Refused( "{}" ).c_str(), "\"text\" is missing" );
	CHECK_EQ( Refused( "[]" ).c_str(), "the parameters have to be an object" );
	CHECK_EQ( Refused( R"({ "text": "a", "txt": 1 })" ).c_str(),
		"test.echo has no parameter \"txt\"" );
	CHECK_EQ( Refused( R"({ "text": 1 })" ).c_str(),
		"\"text\" has to be a string, not number" );
	CHECK_EQ( Refused( R"({ "text": null })" ).c_str(),
		"\"text\" has to be a string, not null" );
	CHECK_EQ( Refused( R"({ "text": "a", "number": "1" })" ).c_str(),
		"\"number\" has to be a number, not \"1\"" );
	CHECK_EQ( Refused( R"({ "text": "a", "side": "up" })" ).c_str(),
		"\"side\" has to be one of \"left\", \"right\", not \"up\"" );
	CHECK_EQ( Refused( R"({ "text": "a", "origin": [1, 2] })" ).c_str(),
		"\"origin\" has to be three numbers, not array" );
	CHECK_EQ( Refused( R"({ "text": "a", "names": ["b", 1] })" ).c_str(),
		"\"names\" has an element that has to be a string, not number" );
	CHECK_EQ( Refused( R"({ "text": "a\u0000" })" ).c_str(),
		"\"text\" has a character 0 in it" );
	CHECK( Refused( R"({ "text": "\u0457" })" ).contains( "Latin-1" ) );
}

TEST( operation, errors ) {
	CHECK_EQ( Run( "test.fail" ).c_str(),
		R"({"ok":false,"error":{"code":"not-found","message":"gone",)"
		R"("file":"maps/a.map","line":12,"hint":"look",)"
		R"("details":{"name":"a"}},"warnings":[]})" );
	CHECK_EQ( Run( "test.error" ).c_str(),
		R"({"ok":false,"error":{"code":"engine-error","message":"bad token",)"
		R"("file":"maps/a.map","line":3},"warnings":[]})" );
	CHECK( Run( "test.fatal" ).contains( "engine-broken" ) );
	CHECK( Run( "test.nothing" ).contains( "unknown-operation" ) );
	CHECK( Run( "test.files" ).contains( "no-data" ) );
}

TEST( operation, warnings ) {
	const auto    table = TestTable();
	idTestEngine  engine;
	idEditSession session( table, engine, {} );

	engine.warnings = { "^1red", "file def/a.def, line 7: odd\n",
		"file without a line" };
	const editAnswer_t answer = session.Run( "test.warn", idJson::Object() );
	CHECK_EQ( answer.ToJson().Find( "warnings" )->Write().c_str(),
		R"([{"message":"mine"},{"message":"red"},)"
		R"({"message":"odd","file":"def/a.def","line":7},)"
		R"({"message":"file without a line"}])" );

	// the next operation starts without them
	CHECK_EQ( session.Run( "test.warn", idJson::Object() ).warnings.size(), 1 );
}

TEST( operation, describe ) {
	const idJson  json = TestTable().Find( "test.echo" )->Describe();
	const idJson &schema = *json.Find( "parameters" );
	const idJson &properties = *schema.Find( "properties" );

	CHECK_EQ( json.Find( "needs" )->GetUTF8().c_str(), "nothing" );
	CHECK_EQ( schema.Find( "required" )->Write().c_str(), R"(["text"])" );
	CHECK_EQ( properties.Find( "side" )->Write().c_str(),
		R"({"type":"string","enum":["left","right"],"description":"",)"
		R"("default":"left"})" );
	CHECK_EQ( properties.Find( "origin" )->Write().c_str(),
		R"({"type":"array","items":{"type":"number"},"minItems":3,)"
		R"("maxItems":3,"description":""})" );
}

// a value that passes the check
static idJson Example( const editParm_t &parm ) {
	switch ( parm.type ) {
		case EDIT_ENUM: return parm.values.front();
		case EDIT_NUMBER:
		case EDIT_INTEGER: return 1;
		case EDIT_VECTOR: return vec3_origin;
		case EDIT_LIST: return idJson::Array();
		case EDIT_KEYS: return idJson::Object();
		default: return "x";
	}
}

/*
================
What the real table has to keep to: names for a command line that don't
collide with those of sk4, and defaults that would pass the check
================
*/
TEST( operation, table ) {
	const idEditOperationTable table = EditOperations_All();

	for ( const idEditOperation &operation : table.GetOperations() ) {
		const std::string_view name = operation.name;

		CHECK_EQ( std::ranges::count( name, '.' ), 1 );
		CHECK( std::string_view( operation.help ).ends_with( '.' ) );

		idJson defaults = idJson::Object();
		bool   isListTaken = false;

		for ( const editParm_t &parm : operation.parms ) {
			for ( const char *own :
				{ "json", "output", "data", "project", "help" } ) {
				CHECK( std::string_view( parm.name ) != own );
			}
			CHECK( parm.help[0] );
			CHECK( !parm.required || parm.defaultValue.IsNull() );
			CHECK( parm.type != EDIT_LIST
				|| ( parm.elements != EDIT_LIST
					&& parm.elements != EDIT_KEYS ) );

			// nothing comes after a list on a command line
			CHECK( !parm.positional || !isListTaken );
			isListTaken |= parm.positional
				&& ( parm.type == EDIT_LIST || parm.type == EDIT_KEYS );

			if ( parm.required ) {
				defaults.Set( parm.name, Example( parm ) );
			} else if ( !parm.defaultValue.IsNull() ) {
				defaults.Set( parm.name, parm.defaultValue );
			}
		}
		CHECK( operation.Check( defaults ).has_value() );
	}
}

TEST( operation, property ) {
	const idJson json = *idJson::Parse(
		R"({"door": {"state": "open"}, "a.b": 1, "origin": [1, 2, 3]})" );

	CHECK_EQ( FindProperty( json, "door.state" )->GetUTF8().c_str(), "open" );
	CHECK_EQ( FindProperty( json, "a.b" )->GetNumber(), 1.0 );
	CHECK_EQ( FindProperty( json, "origin.z" )->GetNumber(), 3.0 );
	CHECK_EQ( FindProperty( json, "origin.0" )->GetNumber(), 1.0 );

	for ( const char *path : { "", "door.", "door.stat", "door.state.x",
			  "origin.3", "origin.w", "origin.-1", "origin.0x" } ) {
		CHECK( FindProperty( json, path ) == nullptr );
	}
}
