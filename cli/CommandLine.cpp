// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "CommandLine.h"

static std::unexpected<editError_t> WrongUse(
	std::string message, std::string hint = "`sk4 --help` says how it works" ) {
	return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
		.message = std::move( message ),
		.hint = std::move( hint ) } );
}

/*
================
ParseNumbers

Numbers with spaces or commas between them, nothing if there is other text
================
*/
static std::optional<idJson::array_t> ParseNumbers( std::string_view text ) {
	idJson::array_t numbers;

	while ( true ) {
		const size_t begin = text.find_first_not_of( " ," );
		if ( begin == std::string_view::npos ) {
			return numbers;
		}
		text.remove_prefix( begin );

		const std::string_view word =
			text.substr( 0, text.find_first_of( " ," ) );
		const char *first = word.data();
		const char *end = first + word.size();
		double      number = 0.0;
		const auto  read = std::from_chars( first, end, number );
		if ( read.ptr != end || read.ec != std::errc() ) {
			return std::nullopt;
		}
		numbers.emplace_back( number );
		text.remove_prefix( word.size() );
	}
}

/*
================
ToJson

An argument as a value of the type. What doesn't fit stays a string, and the
operation says what is wrong with it
================
*/
static idJson ToJson( editParmType_t type, const std::string &text ) {
	if ( type == EDIT_BOOL && ( text == "true" || text == "false" ) ) {
		return text == "true";
	}
	if ( type == EDIT_NUMBER || type == EDIT_INTEGER || type == EDIT_VECTOR ) {
		const auto numbers = ParseNumbers( text );
		if ( numbers && type == EDIT_VECTOR ) {
			return idJson::Array( *numbers );
		}
		if ( numbers && numbers->size() == 1 ) {
			return numbers->front();
		}
	}
	return idJson::FromUTF8( text );
}

/*
================
idCommandLineParser::TakeValue

What follows the = of an option, or else the next argument
================
*/
std::expected<std::string, editError_t> idCommandLineParser::TakeValue(
	const std::string &name, const std::optional<std::string> &value ) {
	if ( value ) {
		return *value;
	}
	if ( next == arguments.size() ) {
		return WrongUse( "--" + name + " wants a value" );
	}
	return arguments[next++];
}

/*
================
idCommandLineParser::AddParm
================
*/
std::expected<void, editError_t> idCommandLineParser::AddParm(
	const editParm_t &parm, const std::string &text ) {
	const idJson *old = line.parms.Find( parm.name );

	if ( parm.type == EDIT_LIST ) {
		idJson list = old ? *old : idJson::Array();
		list.Append( ToJson( parm.elements, text ) );
		line.parms.Set( parm.name, std::move( list ) );
		return {};
	}
	if ( parm.type == EDIT_KEYS ) {
		const size_t equals = text.find( '=' );
		if ( equals == std::string::npos ) {
			return WrongUse( "\"" + text + "\" is no <key>=<value>",
				"quotes go around both: \"origin=0 0 64\"" );
		}

		const std::string key = text.substr( 0, equals );
		idJson            keys = old ? *old : idJson::Object();
		if ( keys.Find( key ) ) {
			return WrongUse( "the key \"" + key + "\" is there twice" );
		}
		keys.Set( key, idJson::FromUTF8( text.substr( equals + 1 ) ) );
		line.parms.Set( parm.name, std::move( keys ) );
		return {};
	}
	if ( old ) {
		return WrongUse(
			std::string( "\"" ) + parm.name + "\" is there twice" );
	}
	line.parms.Set( parm.name, ToJson( parm.type, text ) );
	return {};
}

/*
================
idCommandLineParser::AddPositional
================
*/
std::expected<void, editError_t> idCommandLineParser::AddPositional(
	const std::string &word ) {
	for ( const editParm_t &parm : line.operation->parms ) {
		const bool isFree = parm.type == EDIT_LIST || parm.type == EDIT_KEYS
			|| !line.parms.Find( parm.name );
		if ( parm.positional && isFree ) {
			return AddParm( parm, word );
		}
	}
	return WrongUse( "\"" + word + "\" is one argument too many",
		std::string( "`sk4 describe " ) + line.operation->name
			+ "` shows what it takes" );
}

/*
================
idCommandLineParser::ParseWord
================
*/
std::expected<void, editError_t> idCommandLineParser::ParseWord(
	const std::string &word ) {
	if ( line.operation ) {
		return AddPositional( word );
	}

	line.words.push_back( word );

	if ( line.words.size() == 1 ) {
		if ( word == "describe" ) {
			line.command = TOOL_DESCRIBE;
			return {};
		}
		if ( word == "batch" ) {
			line.command = TOOL_BATCH;
			return {};
		}

		// a noun, or an operation as JSON names it
		const auto hasNoun = [&]( const idEditOperation &operation ) {
			return std::string_view( operation.name ).starts_with( word + "." );
		};
		line.operation = table.Find( word );
		if ( !line.operation
			&& std::ranges::none_of( table.GetOperations(), hasNoun ) ) {
			return std::unexpected( editError_t{ .code = EDIT_UNKNOWN_OPERATION,
				.message = "there is no command \"" + word + "\"",
				.hint = "`sk4 --help` lists them" } );
		}
	} else if ( line.command == TOOL_BATCH
		|| ( line.command == TOOL_DESCRIBE && line.words.size() > 2 ) ) {
		return WrongUse( "\"" + word + "\" is one argument too many" );
	} else if ( line.command == TOOL_HELP ) {
		line.operation = table.Find( line.words[0] + "." + word );
		if ( !line.operation ) {
			return std::unexpected( editError_t{ .code = EDIT_UNKNOWN_OPERATION,
				.message = "\"" + line.words[0] + "\" can't \"" + word + "\"",
				.hint =
					"`sk4 " + line.words[0] + " --help` lists what it can" } );
		}
	}

	if ( line.operation ) {
		line.command = TOOL_RUN;
	}
	return {};
}

/*
================
idCommandLineParser::ParseOption
================
*/
std::expected<void, editError_t> idCommandLineParser::ParseOption(
	std::string_view argument ) {
	argument.remove_prefix( 2 );

	const size_t               equals = argument.find( '=' );
	const std::string          name( argument.substr( 0, equals ) );
	std::optional<std::string> given;
	if ( equals != std::string_view::npos ) {
		given = argument.substr( equals + 1 );
	}

	if ( name == "help" ) {
		wantsHelp = true;
		return {};
	}

	const struct {
		const char *name;
		bool       &isSet;
	} flags[] = {
		{ "verbose", line.isVerbose },
		{ "dry-run", line.isDryRun },
		{ "atomic", line.isAtomic },
	};
	for ( const auto &flag : flags ) {
		if ( name == flag.name && !given ) {
			flag.isSet = true;
			return {};
		}
	}

	// true needs no value
	const editParm_t *parm =
		line.operation ? line.operation->FindParm( name ) : nullptr;
	if ( parm && parm->type == EDIT_BOOL ) {
		return AddParm( *parm, given.value_or( "true" ) );
	}

	std::optional<std::string> *const own = name == "json" ? &line.json
		: name == "data"                                   ? &line.data
		: name == "project"                                ? &line.project
														   : nullptr;
	if ( !parm && !own && name != "output" ) {
		return WrongUse( "there is no option --" + name,
			line.operation ? std::string( "`sk4 describe " )
					+ line.operation->name + "` shows what it takes"
						   : "options of an operation come after its name" );
	}

	const auto value = TakeValue( name, given );
	if ( !value ) {
		return std::unexpected( value.error() );
	}

	if ( parm ) {
		return AddParm( *parm, *value );
	}
	if ( own ) {
		*own = *value;
		return {};
	}
	if ( *value != "text" && *value != "json" ) {
		return WrongUse( "--output is text or json, not " + *value );
	}
	line.output = *value == "text" ? OUTPUT_TEXT : OUTPUT_JSON;
	return {};
}

/*
================
idCommandLineParser::Parse
================
*/
std::expected<commandLine_t, editError_t> idCommandLineParser::Parse(
	std::vector<std::string> given ) {
	bool onlyWords = false;

	arguments = std::move( given );
	next = 0;
	line = {};
	wantsHelp = false;

	while ( next < arguments.size() ) {
		const std::string argument = arguments[next++];

		if ( !onlyWords && argument == "--" ) {
			onlyWords = true;
			continue;
		}

		const bool isOption = !onlyWords && argument.starts_with( "--" );
		const auto parsed =
			isOption ? ParseOption( argument ) : ParseWord( argument );
		if ( !parsed ) {
			return std::unexpected( parsed.error() );
		}
	}

	if ( wantsHelp ) {
		line.command = TOOL_HELP;
	}
	if ( line.isAtomic && !wantsHelp
		&& ( line.command != TOOL_BATCH || line.isDryRun ) ) {
		return WrongUse( line.isDryRun ? "--dry-run is atomic by itself"
									   : "--atomic is for a batch" );
	}
	if ( line.isDryRun && line.command == TOOL_RUN
		&& !line.operation->changes ) {
		return WrongUse( std::string( line.operation->name )
			+ " changes no files, so it has no --dry-run" );
	}
	if ( line.json && line.command == TOOL_RUN
		&& !line.parms.GetObject().empty() ) {
		return WrongUse( "--json gives all the parameters, so there can't be "
						 "others" );
	}
	return line;
}
