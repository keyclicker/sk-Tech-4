// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "Help.h"

/*
==============================================================================

    Help, made from the table of operations

==============================================================================
*/

using helpRows_t = std::vector<std::pair<std::string, std::string>>;

static constexpr size_t HELP_WIDTH = 79;

/*
================
Wrap

Lines that end before HELP_WIDTH, all but the first behind an indent
================
*/
static std::string Wrap( std::string_view text, size_t indent ) {
	const size_t width = HELP_WIDTH - indent;
	std::string  lines;

	while ( text.size() > width ) {
		const size_t space = text.rfind( ' ', width );
		if ( space == std::string_view::npos ) {
			break;
		}
		lines.append( text.substr( 0, space ) ) += "\n";
		lines.append( indent, ' ' );
		text.remove_prefix( space + 1 );
	}
	return lines.append( text ) + "\n";
}

/*
================
Table

Two columns
================
*/
static std::string Table( const helpRows_t &rows ) {
	size_t left = 0;
	for ( const auto &[name, help] : rows ) {
		left = std::max( left, name.size() );
	}
	left += 4;

	std::string text;
	for ( const auto &[name, help] : rows ) {
		text += "  " + name + std::string( left - 2 - name.size(), ' ' );
		text += Wrap( help, left );
	}
	return text;
}

// `file.read` is `file read` on a command line
static std::string CommandName( const idEditOperation &operation ) {
	std::string name = operation.name;

	std::ranges::replace( name, '.', ' ' );
	return name;
}

/*
================
OperationList
================
*/
static std::string OperationList(
	const idEditOperationTable &table, const std::string &noun ) {
	helpRows_t rows;

	for ( const idEditOperation &operation : table.GetOperations() ) {
		if ( noun.empty()
			|| std::string_view( operation.name ).starts_with( noun + "." ) ) {
			rows.emplace_back( CommandName( operation ), operation.help );
		}
	}
	return Table( rows );
}

/*
================
ValueText

What to put in the place of a value
================
*/
static std::string ValueText( const editParm_t &parm, editParmType_t type ) {
	switch ( type ) {
		case EDIT_STRING: return "<text>";
		case EDIT_PATH: return "<path>";
		case EDIT_NUMBER:
		case EDIT_INTEGER: return "<number>";
		case EDIT_BOOL: return "";
		case EDIT_VECTOR: return "\"<x> <y> <z>\"";
		case EDIT_VALUE: return "<value>";
		case EDIT_LIST: return ValueText( parm, parm.elements );
		case EDIT_KEYS: return "<key>=<value>";
		case EDIT_ENUM: break;
	}

	std::string text;
	for ( const char *value : parm.values ) {
		text += text.empty() ? "" : "|";
		text += value;
	}
	return text;
}

/*
================
ParmHelp
================
*/
static std::string ParmHelp( const editParm_t &parm ) {
	std::string help = parm.help;

	// what nothing means is in the help already
	const idJson &value = parm.defaultValue;
	const bool    isEmpty = value == idJson( "" ) || value == idJson::Array()
		|| value == idJson( false );
	if ( !value.IsNull() && !isEmpty ) {
		help += " (default: "
			+ ( value.IsString() ? value.GetUTF8() : value.Write() ) + ")";
	}
	return help;
}

/*
================
OperationHelp
================
*/
static std::string OperationHelp( const idEditOperation &operation ) {
	std::string usage = "usage: sk4 " + CommandName( operation );
	helpRows_t  positional;
	helpRows_t  options;

	for ( const editParm_t &parm : operation.parms ) {
		if ( parm.positional ) {
			const std::string name = parm.type == EDIT_KEYS ? "<key>=<value>..."
															: std::string( "<" )
					+ parm.name + ">" + ( parm.type == EDIT_LIST ? "..." : "" );
			usage += parm.required ? " " + name : " [" + name + "]";
			positional.emplace_back( name, ParmHelp( parm ) );
			continue;
		}

		std::string       name = std::string( "--" ) + parm.name;
		const std::string value = ValueText( parm, parm.type );
		name += value.empty() ? "" : " " + value;
		if ( parm.required ) {
			usage += " " + name;
		}
		options.emplace_back( name, ParmHelp( parm ) );
	}

	std::string text = usage + ( options.empty() ? "" : " [options]" ) + "\n\n"
		+ Wrap( operation.help, 0 );
	if ( !positional.empty() ) {
		text += "\narguments:\n" + Table( positional );
	}
	if ( !options.empty() ) {
		text += "\noptions:\n" + Table( options );
	}
	return text + "\n`sk4 --help` has the options of all operations.\n";
}

/*
================
BatchHelp
================
*/
static std::string BatchHelp() {
	const helpRows_t options = {
		{ "--atomic",
			"write the changes at the end, if no line has failed. One more "
			"answer says so" },
		{ "--dry-run",
			"write nothing, and answer to each line with its changes as a "
			"diff" },
	};

	return "usage: sk4 batch [options] < <file>\n\n"
		+ Wrap( "Read operations from stdin, a JSON object per line, and "
				"answer to each with a line. It is much faster than a call "
				"for each, and a game that `game.start` has started lives "
				"until the batch ends.",
			0 )
		+ "\nlike this:\n"
		  "  {\"operation\": \"map.create\", \"parameters\": {\"map\": "
		  "\"room\"}}\n"
		  "  {\"operation\": \"entity.create\", \"parameters\": {\"map\": "
		  "\"room\", \"class\": \"light\"}}\n\n"
		+ Wrap( "Names and parameters are those of `sk4 describe "
				"<operation>`: numbers are numbers, a vector is a list of "
				"three, and `keys` is an object of strings.",
			0 )
		+ "\n"
		+ Wrap( "A line that fails doesn't stop those that follow. The exit "
				"code is 1 if one has failed.",
			0 )
		+ "\noptions:\n" + Table( options )
		+ "\n`sk4 --help` has the options of all operations.\n";
}

/*
================
DescribeHelp
================
*/
static std::string DescribeHelp() {
	return "usage: sk4 describe [<operation>]\n\n"
		+ Wrap( "Show an operation, like `brush.create`, or all of them: what "
				"they do and their parameters as JSON Schema. The parameters "
				"are those of `--json` and of a line of `sk4 batch`.",
			0 );
}

/*
================
GeneralHelp
================
*/
static std::string GeneralHelp( const idEditOperationTable &table ) {
	const helpRows_t commands = {
		{ "describe [<operation>]", "all of this as JSON Schema" },
		{ "batch",
			"read operations from stdin, a JSON object per line: "
			"{\"operation\": \"file.read\", \"parameters\": {...}}. "
			"Answer with a line each" },
	};
	const helpRows_t options = {
		{ "--json <object>|-", "all parameters at once, - reads stdin" },
		{ "--output text|json",
			"text on a terminal and JSON elsewhere, if "
			"it isn't given" },
		{ "--data <folder>",
			"the game data, a folder with base/ or demo/. "
			"Otherwise SKTECH4_DATA, or \"data\" in "
			"~/.config/sktech4/sk4.json" },
		{ "--project <folder>",
			"the project. Otherwise the one that this "
			"folder is in" },
		{ "--dry-run", "write nothing, and answer with the changes as a diff" },
		{ "--atomic",
			"a batch writes its changes at the end, if no line has failed. "
			"One more answer says so" },
		{ "--verbose", "all that the engine prints, on stderr" },
		{ "--help", "about sk4, a noun or an operation" },
		{ "--", "no options after this" },
	};
	const helpRows_t codes = {
		{ "0", "done" },
		{ "1", "the operation failed" },
		{ "2", "it was called wrong" },
		{ "3", "the engine broke" },
	};

	return "usage: sk4 <noun> <verb> [arguments] [options]\n\noperations:\n"
		+ OperationList( table, "" ) + "\nmore commands:\n" + Table( commands )
		+ "\noptions of all of them:\n" + Table( options ) + "\nexit codes:\n"
		+ Table( codes );
}

std::string HelpText(
	const idEditOperationTable &table, const std::vector<std::string> &words ) {
	if ( words.empty() ) {
		return GeneralHelp( table );
	}
	if ( words[0] == "batch" ) {
		return BatchHelp();
	}
	if ( words[0] == "describe" ) {
		return DescribeHelp();
	}

	const idEditOperation *operation =
		table.Find( words.size() == 1 ? words[0] : words[0] + "." + words[1] );
	if ( operation ) {
		return OperationHelp( *operation );
	}

	const std::string operations = OperationList( table, words[0] );
	return operations.empty() ? GeneralHelp( table )
							  : "usage: sk4 " + words[0]
			+ " <verb> [arguments] [options]\n\noperations:\n" + operations;
}
