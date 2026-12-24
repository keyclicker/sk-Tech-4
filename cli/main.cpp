// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../edit/Operations.h"
#include "../sys/sys_tool.h"
#include "CommandLine.h"
#include "Help.h"
#include "Output.h"
#include "Settings.h"
#include "ToolEngine.h"

/*
==============================================================================

    sk4

    Turns a command line into an operation and its result into text, or does
    that many times over for `batch`. See docs/cli.md.

==============================================================================
*/

class idTool {
public:
	explicit idTool( FILE *out ) : out( out ) {}

	toolExit_t Run( std::vector<std::string> arguments );

private:
	FILE                      *out;
	const idEditOperationTable table = EditOperations_All();

	editResult_t<idJson> Describe(
		const std::vector<std::string> &words ) const;
	toolExit_t RunBatch( idEditSession &session, idToolOutput &output ) const;

	static editAnswer_t RunLine(
		idEditSession &session, std::string_view line );
};

/*
================
ParseJson

A text that comes from outside as JSON
================
*/
static std::expected<idJson, editError_t> ParseJson( std::string_view text ) {
	return idJson::Parse( text ).transform_error(
		[]( const jsonError_t &error ) {
			return editError_t{ .code = EDIT_BAD_JSON,
				.message = error.message,
				.line = error.line };
		} );
}

/*
================
idTool::Describe
================
*/
editResult_t<idJson> idTool::Describe(
	const std::vector<std::string> &words ) const {
	if ( words.size() > 1 ) {
		const idEditOperation *operation = table.Find( words[1] );
		if ( !operation ) {
			return std::unexpected( editError_t{ .code = EDIT_UNKNOWN_OPERATION,
				.message = "there is no operation \"" + words[1] + "\"",
				.hint = "their names are like `file.read`" } );
		}
		return operation->Describe();
	}

	idJson operations = idJson::Array();
	for ( const idEditOperation &operation : table.GetOperations() ) {
		operations.Append( operation.Describe() );
	}

	const char *kinds[] = { "called wrong", "failed", "engine broke" };
	idJson      errors = idJson::Array();
	for ( int i = 0; i < EDIT_NUM_ERROR_CODES; i++ ) {
		const auto code = static_cast<editErrorCode_t>( i );
		errors.Append( idJson::Object( {
			{ "code", EditError_Name( code ) },
			{ "kind", kinds[EditError_Kind( code )] },
			{ "help", EditError_Help( code ) },
		} ) );
	}
	return idJson::Object( {
		{ "operations", operations },
		{ "errors", errors },
	} );
}

/*
================
idTool::RunLine

One line of a batch
================
*/
editAnswer_t idTool::RunLine( idEditSession &session, std::string_view line ) {
	const auto invalid = []( std::string message ) {
		return editAnswer_t{
			std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
				.message = std::move( message ),
				.hint = "a line is {\"operation\": \"file.read\", "
						"\"parameters\": {\"path\": \"default.cfg\"}}" } ),
			{}
		};
	};

	const auto json = ParseJson( line );
	if ( !json ) {
		return { std::unexpected( json.error() ), {} };
	}
	if ( !json->IsObject() ) {
		return invalid( "a line has to be an object" );
	}

	std::string operation;
	idJson      parms = idJson::Object();
	for ( const auto &[name, value] : json->GetObject() ) {
		if ( name == "operation" && value.IsString() ) {
			operation = value.GetUTF8();
		} else if ( name == "parameters" ) {
			parms = value;
		} else {
			return invalid( "\"" + name + "\" is unknown or no string" );
		}
	}
	if ( operation.empty() ) {
		return invalid( "\"operation\" is missing" );
	}
	return session.Run( operation, parms );
}

/*
================
idTool::RunBatch

An operation that fails doesn't stop the others, a broken engine does
================
*/
toolExit_t idTool::RunBatch(
	idEditSession &session, idToolOutput &output ) const {
	toolExit_t  worst = TOOL_DONE;
	std::string line;

	while ( std::getline( std::cin, line ) ) {
		const editAnswer_t answer = RunLine( session, line );
		output.Write( answer );

		if ( answer.result ) {
			continue;
		}
		if ( answer.result.error().code == EDIT_ENGINE_BROKEN ) {
			return TOOL_ENGINE_BROKE;
		}

		// sk4 was called right, whatever is in the lines
		const toolExit_t exit = ExitCode( answer );
		worst =
			std::max( worst, exit == TOOL_ENGINE_BROKE ? exit : TOOL_FAILED );
	}

	if ( session.GetSettings().saving == EDIT_SAVE_AT_END ) {
		const editAnswer_t answer = session.Finish();

		output.Write( answer );
		worst = std::max( worst, ExitCode( answer ) );
	}
	return worst;
}

/*
================
idTool::Run
================
*/
toolExit_t idTool::Run( std::vector<std::string> arguments ) {
	idCommandLineParser parser( table );
	const auto          line = parser.Parse( std::move( arguments ) );

	const toolOutput_t wanted = parser.GetLine().output;
	const bool         isText = wanted == OUTPUT_TEXT
		|| ( wanted == OUTPUT_AUTO && Sys_IsTerminal( out ) );
	const bool   isBatch = parser.GetLine().command == TOOL_BATCH;
	idToolOutput output( out, !isText || isBatch );

	const auto fail = [&]( const editError_t &error ) {
		const editAnswer_t answer = { std::unexpected( error ), {} };
		output.Write( answer );
		return ExitCode( answer );
	};

	if ( !line ) {
		return fail( line.error() );
	}

	if ( line->command == TOOL_HELP ) {
		fputs( HelpText( table, line->words ).c_str(), out );
		return TOOL_DONE;
	}
	if ( line->command == TOOL_DESCRIBE ) {
		const editAnswer_t answer = { Describe( line->words ), {} };
		if ( isText && answer.result ) {
			fputs( ( answer.result->Write( true ) + "\n" ).c_str(), out );
		} else {
			output.Write( answer );
		}
		return ExitCode( answer );
	}

	idJson parms = line->parms;
	if ( line->json ) {
		const std::string text = *line->json == "-"
			? std::string( std::istreambuf_iterator<char>( std::cin ), {} )
			: *line->json;
		const auto        json = ParseJson( text );
		if ( !json ) {
			return fail( json.error() );
		}
		parms = *json;
	}

	const auto settings = FindSettings( *line );
	if ( !settings ) {
		return fail( settings.error() );
	}

	output.PrepareForCrash();
	idToolEngine  engine( line->isVerbose );
	idEditSession session( table, engine, *settings );

	if ( isBatch ) {
		return RunBatch( session, output );
	}

	const editAnswer_t answer = session.Run( line->operation->name, parms );
	output.Write( answer, line->operation->text );
	return ExitCode( answer );
}

int main( int argc, char **argv ) {
	Sys_InitTool();

	idTool tool( Sys_TakeStdout() );
	Sys_ExitTool( tool.Run( { argv + 1, argv + argc } ) );
}
