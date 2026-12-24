// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../sys/sys_tool.h"
#include "Output.h"

toolExit_t ExitCode( const editAnswer_t &answer ) {
	if ( answer.result ) {
		return TOOL_DONE;
	}

	switch ( EditError_Kind( answer.result.error().code ) ) {
		case EDIT_CALLED_WRONG: return TOOL_CALLED_WRONG;
		case EDIT_FAILED: return TOOL_FAILED;
		case EDIT_ENGINE_BROKE: break;
	}
	return TOOL_ENGINE_BROKE;
}

/*
================
AppendText

A list has a line for each element, but numbers go together: most of them are
a place
================
*/
static void AppendText( std::string &out, const idJson &value, int depth ) {
	const std::string indent( depth * 2, ' ' );

	const auto isPlain = []( const idJson &json ) {
		return !json.IsArray() && !json.IsObject();
	};
	const auto plainText = []( const idJson &json ) {
		return json.IsString() ? json.GetUTF8() : json.Write();
	};

	const auto isNumbers = []( const idJson &json ) {
		return json.IsArray() && !json.GetArray().empty()
			&& std::ranges::all_of( json.GetArray(), &idJson::IsNumber );
	};
	const auto numbersText = []( const idJson &json ) {
		std::string text;
		for ( const idJson &number : json.GetArray() ) {
			text += ( text.empty() ? "" : " " ) + number.Write();
		}
		return text;
	};

	if ( isNumbers( value ) ) {
		out += indent + numbersText( value ) + "\n";
	} else if ( value.IsArray() ) {
		for ( const idJson &element : value.GetArray() ) {
			if ( isPlain( element ) ) {
				out += indent + plainText( element ) + "\n";
			} else {
				AppendText( out, element, depth );
			}
		}
	} else if ( value.IsObject() ) {
		for ( const auto &[name, member] : value.GetObject() ) {
			if ( isPlain( member ) ) {
				out += indent + name + ": " + plainText( member ) + "\n";
			} else if ( isNumbers( member ) ) {
				out += indent + name + ": " + numbersText( member ) + "\n";
			} else {
				out += indent + name + ":\n";
				AppendText( out, member, depth + 1 );
			}
		}
	} else {
		out += plainText( value );
	}
}

std::string ToText( const idJson &value ) {
	std::string out;

	AppendText( out, value, 0 );
	if ( !out.empty() && !out.ends_with( '\n' ) ) {
		out += '\n';
	}
	return out;
}

/*
================
MessageText

An error or a warning as JSON, in the form of compilers: `file:line: message`
================
*/
static std::string MessageText( const idJson &json ) {
	std::string text;

	if ( const idJson *file = json.Find( "file" ) ) {
		const idJson *line = json.Find( "line" );

		text += file->GetUTF8() + ":";
		text += line ? line->Write() + ": " : " ";
	}
	return text + json.Find( "message" )->GetUTF8() + "\n";
}

static std::string WarningText( const editWarning_t &warning ) {
	return "sk4: warning: " + MessageText( EditWarning_ToJson( warning ) );
}

/*
================
ErrorText
================
*/
static std::string ErrorText( const editError_t &error ) {
	const idJson json = EditError_ToJson( error );
	std::string  text = "sk4: " + MessageText( json );

	if ( const idJson *hint = json.Find( "hint" ) ) {
		text += "     " + hint->GetUTF8() + "\n";
	}
	return text;
}

/*
================
idToolOutput::Write
================
*/
void idToolOutput::Write(
	const editAnswer_t &answer, std::string_view member ) {
	if ( isJson ) {
		fputs( ( answer.ToJson().Write() + "\n" ).c_str(), out );

		// a program at the other end may wait for it
		fflush( out );
		return;
	}

	// after what the engine has to say about it
	fflush( stdout );
	for ( const editWarning_t &warning : answer.warnings ) {
		fputs( WarningText( warning ).c_str(), stderr );
	}

	if ( !answer.result ) {
		fputs( ErrorText( answer.result.error() ).c_str(), stderr );
	} else if ( answer.result->Find( "dryRun" ) ) {
		// a diff that `patch` and Git take
		for ( const idJson &file :
			answer.result->Find( "files" )->GetArray() ) {
			fputs( file.Find( "diff" )->GetUTF8().c_str(), out );
		}
	} else {
		const idJson *part =
			member.empty() ? nullptr : answer.result->Find( member );
		fputs( ToText( part ? *part : *answer.result ).c_str(), out );
	}
	fflush( out );
}

/*
================
idToolOutput::PrepareForCrash
================
*/
void idToolOutput::PrepareForCrash() {
	const editError_t error = { .code = EDIT_ENGINE_BROKEN,
		.message = "the engine crashed, stderr says where",
		.hint = "--verbose shows what it did before" };

	if ( isJson ) {
		crashAnswer =
			editAnswer_t{ std::unexpected( error ), {} }.ToJson().Write()
			+ "\n";
	} else {
		crashAnswer = ErrorText( error );
	}
	Sys_SetCrashAnswer( isJson ? out : stderr, crashAnswer, TOOL_ENGINE_BROKE );
}
