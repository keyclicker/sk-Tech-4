/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"

#include <algorithm>
#include <list>
#include <vector>

/*
==============================================================================

    idCmdSystemLocal

==============================================================================
*/

struct commandDef_t {
	idStr           name;
	cmdFunction_t   function;
	argCompletion_t argCompletion;
	int             flags;
	idStr           description;
};

using commandList_t = std::list<commandDef_t>;

class idCmdSystemLocal : public idCmdSystem {
public:
	void Init() override;
	void Shutdown() override;

	void AddCommand( const char *cmdName, cmdFunction_t function, int flags,
		const char     *description,
		argCompletion_t argCompletion = nullptr ) override;
	void RemoveCommand( const char *cmdName ) override;
	void RemoveFlaggedCommands( int flags ) override;

	void CommandCompletion( void ( *callback )( const char *s ) ) override;
	void ArgCompletion(
		const char *cmdString, void ( *callback )( const char *s ) ) override;

	void BufferCommandText( cmdExecution_t exec, const char *text ) override;
	void ExecuteCommandBuffer() override;

	void ArgCompletion_FolderExtension( const idCmdArgs &args,
		void ( *callback )( const char *s ), const char *folder,
		int stripFolder, ... ) override;
	void ArgCompletion_DeclName( const idCmdArgs &args,
		void ( *callback )( const char *s ), int type ) override;

	void BufferCommandArgs(
		cmdExecution_t exec, const idCmdArgs &args ) override;

	void SetupReloadEngine( const idCmdArgs &args ) override;
	bool PostReloadEngine() override;

	void SetWait( int numFrames ) { wait = std::max( numFrames, 0 ); }
	const commandList_t &GetCommands() const { return commands; }

private:
	static const int MAX_CMD_BUFFER = 0x10000;

	// the command that ran last comes first
	commandList_t commands;

	int  wait;                    // frames to leave the buffer alone
	int  textLength;              // always below MAX_CMD_BUFFER
	char textBuf[MAX_CMD_BUFFER]; // not terminated

	idStr     completionString;
	idStrList completionParms;

	// piggybacks on the text buffer, avoids tokenize again and screwing it up
	idList<idCmdArgs> tokenizedCmds;

	// a command stored to be executed after a reloadEngine and all associated
	// commands have been processed
	idCmdArgs postReload;

	bool CommandIsAllowed( const commandDef_t &cmd ) const;
	int LineLength() const;
	void ExecuteTokenizedString( const idCmdArgs &args );
	void ExecuteCommandText( const char *text );
	void InsertCommandText( const char *text );
	void AppendCommandText( const char *text );

	static void ListByFlags( const idCmdArgs &args, cmdFlags_t flags );
	static void List_f( const idCmdArgs &args );
	static void SystemList_f( const idCmdArgs &args );
	static void RendererList_f( const idCmdArgs &args );
	static void SoundList_f( const idCmdArgs &args );
	static void GameList_f( const idCmdArgs &args );
	static void ToolList_f( const idCmdArgs &args );
	static void Exec_f( const idCmdArgs &args );
	static void Vstr_f( const idCmdArgs &args );
	static void Echo_f( const idCmdArgs &args );
	static void Parse_f( const idCmdArgs &args );
	static void Wait_f( const idCmdArgs &args );
};

idCmdSystemLocal cmdSystemLocal;
idCmdSystem     *cmdSystem = &cmdSystemLocal;

/*
============
idCmdSystemLocal::ListByFlags
============
*/
void idCmdSystemLocal::ListByFlags( const idCmdArgs &args, cmdFlags_t flags ) {
	idStr match = args.Args( 1, -1 );
	match.Replace( " ", "" );

	std::vector<const commandDef_t *> matches;
	for ( const commandDef_t &cmd : cmdSystemLocal.GetCommands() ) {
		if ( !( cmd.flags & flags ) ) {
			continue;
		}
		if ( match.IsEmpty() || cmd.name.Filter( match, false ) ) {
			matches.push_back( &cmd );
		}
	}

	std::ranges::sort(
		matches, []( const commandDef_t *a, const commandDef_t *b ) {
			return a->name.Icmp( b->name ) < 0;
		} );

	for ( const commandDef_t *cmd : matches ) {
		common->Printf(
			"  %-21s %s\n", cmd->name.c_str(), cmd->description.c_str() );
	}

	common->Printf( "%zu commands\n", matches.size() );
}

/*
============
idCmdSystemLocal::List_f
============
*/
void idCmdSystemLocal::List_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_ALL );
}

/*
============
idCmdSystemLocal::SystemList_f
============
*/
void idCmdSystemLocal::SystemList_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_SYSTEM );
}

/*
============
idCmdSystemLocal::RendererList_f
============
*/
void idCmdSystemLocal::RendererList_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_RENDERER );
}

/*
============
idCmdSystemLocal::SoundList_f
============
*/
void idCmdSystemLocal::SoundList_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_SOUND );
}

/*
============
idCmdSystemLocal::GameList_f
============
*/
void idCmdSystemLocal::GameList_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_GAME );
}

/*
============
idCmdSystemLocal::ToolList_f
============
*/
void idCmdSystemLocal::ToolList_f( const idCmdArgs &args ) {
	idCmdSystemLocal::ListByFlags( args, CMD_FL_TOOL );
}

/*
===============
idCmdSystemLocal::Exec_f
===============
*/
void idCmdSystemLocal::Exec_f( const idCmdArgs &args ) {
	char *f;
	int   len;
	idStr filename;

	if ( args.Argc() != 2 ) {
		common->Printf( "exec <filename> : execute a script file\n" );
		return;
	}

	filename = args.Argv( 1 );
	filename.DefaultFileExtension( ".cfg" );
	len = fileSystem->ReadFile(
		filename, reinterpret_cast<void **>( &f ), nullptr );
	if ( !f ) {
		common->Printf( "couldn't exec %s\n", args.Argv( 1 ) );
		return;
	}
	common->Printf( "execing %s\n", args.Argv( 1 ) );

	cmdSystemLocal.BufferCommandText( CMD_EXEC_INSERT, f );

	fileSystem->FreeFile( f );
}

/*
===============
idCmdSystemLocal::Vstr_f

Inserts the current value of a cvar as command text
===============
*/
void idCmdSystemLocal::Vstr_f( const idCmdArgs &args ) {
	const char *v;

	if ( args.Argc() != 2 ) {
		common->Printf( "vstr <variablename> : execute a variable command\n" );
		return;
	}

	v = cvarSystem->GetCVarString( args.Argv( 1 ) );

	cmdSystemLocal.BufferCommandText( CMD_EXEC_APPEND, va( "%s\n", v ) );
}

/*
===============
idCmdSystemLocal::Echo_f

Just prints the rest of the line to the console
===============
*/
void idCmdSystemLocal::Echo_f( const idCmdArgs &args ) {
	int i;

	for ( i = 1; i < args.Argc(); i++ ) {
		common->Printf( "%s ", args.Argv( i ) );
	}
	common->Printf( "\n" );
}

/*
============
idCmdSystemLocal::Wait_f

Causes execution of the remainder of the command buffer to be delayed until next
frame.
============
*/
void idCmdSystemLocal::Wait_f( const idCmdArgs &args ) {
	if ( args.Argc() == 2 ) {
		cmdSystemLocal.SetWait( atoi( args.Argv( 1 ) ) );
	} else {
		cmdSystemLocal.SetWait( 1 );
	}
}

/*
============
idCmdSystemLocal::Parse_f

This just prints out how the rest of the line was parsed, as a debugging tool.
============
*/
void idCmdSystemLocal::Parse_f( const idCmdArgs &args ) {
	int i;

	for ( i = 0; i < args.Argc(); i++ ) {
		common->Printf( "%i: %s\n", i, args.Argv( i ) );
	}
}

/*
============
idCmdSystemLocal::Init
============
*/
void idCmdSystemLocal::Init() {
	AddCommand( "listCmds", List_f, CMD_FL_SYSTEM, "lists commands" );
	AddCommand( "listSystemCmds", SystemList_f, CMD_FL_SYSTEM,
		"lists system commands" );
	AddCommand( "listRendererCmds", RendererList_f, CMD_FL_SYSTEM,
		"lists renderer commands" );
	AddCommand(
		"listSoundCmds", SoundList_f, CMD_FL_SYSTEM, "lists sound commands" );
	AddCommand(
		"listGameCmds", GameList_f, CMD_FL_SYSTEM, "lists game commands" );
	AddCommand(
		"listToolCmds", ToolList_f, CMD_FL_SYSTEM, "lists tool commands" );
	AddCommand( "exec", Exec_f, CMD_FL_SYSTEM, "executes a config file",
		ArgCompletion_ConfigName );
	AddCommand( "vstr", Vstr_f, CMD_FL_SYSTEM,
		"inserts the current value of a cvar as command text" );
	AddCommand( "echo", Echo_f, CMD_FL_SYSTEM, "prints text" );
	AddCommand( "parse", Parse_f, CMD_FL_SYSTEM, "prints tokenized string" );
	AddCommand( "wait", Wait_f, CMD_FL_SYSTEM,
		"delays remaining buffered commands one or more frames" );

	completionString = "*";

	textLength = 0;
}

/*
============
idCmdSystemLocal::Shutdown
============
*/
void idCmdSystemLocal::Shutdown() {
	commands.clear();

	completionString.Clear();
	completionParms.Clear();
	tokenizedCmds.Clear();
	postReload.Clear();
}

/*
============
idCmdSystemLocal::AddCommand
============
*/
void idCmdSystemLocal::AddCommand( const char *cmdName, cmdFunction_t function,
	int flags, const char *description, argCompletion_t argCompletion ) {
	// fail if the command already exists
	for ( const commandDef_t &cmd : commands ) {
		if ( cmd.name.Cmp( cmdName ) != 0 ) {
			continue;
		}

		if ( function != cmd.function ) {
			common->Printf(
				"idCmdSystemLocal::AddCommand: %s already defined\n", cmdName );
		}
		return;
	}

	commands.push_front( { .name = cmdName,
		.function = function,
		.argCompletion = argCompletion,
		.flags = flags,
		.description = description } );
}

/*
============
idCmdSystemLocal::RemoveCommand
============
*/
void idCmdSystemLocal::RemoveCommand( const char *cmdName ) {
	std::erase_if( commands, [cmdName]( const commandDef_t &cmd ) {
		return cmd.name.Cmp( cmdName ) == 0;
	} );
}

/*
============
idCmdSystemLocal::RemoveFlaggedCommands
============
*/
void idCmdSystemLocal::RemoveFlaggedCommands( int flags ) {
	std::erase_if( commands,
		[flags]( const commandDef_t &cmd ) { return cmd.flags & flags; } );
}

/*
============
idCmdSystemLocal::CommandCompletion
============
*/
void idCmdSystemLocal::CommandCompletion(
	void ( *callback )( const char *s ) ) {
	for ( const commandDef_t &cmd : commands ) {
		callback( cmd.name );
	}
}

/*
============
idCmdSystemLocal::ArgCompletion
============
*/
void idCmdSystemLocal::ArgCompletion(
	const char *cmdString, void ( *callback )( const char *s ) ) {
	idCmdArgs args;
	args.TokenizeString( cmdString, false );

	for ( const commandDef_t &cmd : commands ) {
		if ( cmd.argCompletion && cmd.name.Icmp( args.Argv( 0 ) ) == 0 ) {
			cmd.argCompletion( args, callback );
			break;
		}
	}
}

/*
============
idCmdSystemLocal::CommandIsAllowed

Cheats and tools are off in a multiplayer game that doesn't allow them.
============
*/
bool idCmdSystemLocal::CommandIsAllowed( const commandDef_t &cmd ) const {
	if ( !( cmd.flags & ( CMD_FL_CHEAT | CMD_FL_TOOL ) ) ) {
		return true;
	}

	return !session || !session->IsMultiplayer()
		|| cvarSystem->GetCVarBool( "net_allowCheats" );
}

/*
============
idCmdSystemLocal::ExecuteTokenizedString
============
*/
void idCmdSystemLocal::ExecuteTokenizedString( const idCmdArgs &args ) {
	// execute the command line
	if ( !args.Argc() ) {
		return; // no tokens
	}

	// check registered command functions
	const auto cmd =
		std::ranges::find_if( commands, [&args]( const commandDef_t &c ) {
			return c.name.Icmp( args.Argv( 0 ) ) == 0;
		} );

	if ( cmd != commands.end() ) {
		// the command will be found faster the next time it is used
		commands.splice( commands.begin(), commands, cmd );

		if ( !CommandIsAllowed( *cmd ) ) {
			common->Printf( "Command '%s' not valid in multiplayer mode.\n",
				cmd->name.c_str() );
			return;
		}

		// perform the action, which may remove the command
		if ( cmd->function ) {
			cmd->function( args );
			return;
		}
	}

	// check cvars
	if ( cvarSystem->Command( args ) ) {
		return;
	}

	common->Printf( "Unknown command '%s'\n", args.Argv( 0 ) );
}

/*
============
idCmdSystemLocal::ExecuteCommandText

Tokenizes, then executes.
============
*/
void idCmdSystemLocal::ExecuteCommandText( const char *text ) {
	ExecuteTokenizedString( idCmdArgs( text, false ) );
}

/*
============
idCmdSystemLocal::InsertCommandText

Adds command text immediately after the current command
Adds a \n to the text
============
*/
void idCmdSystemLocal::InsertCommandText( const char *text ) {
	const int len = strlen( text ) + 1;
	if ( textLength + len >= MAX_CMD_BUFFER ) {
		common->Printf( "idCmdSystemLocal::InsertText: buffer overflow\n" );
		return;
	}

	// move the existing command text
	memmove( textBuf + len, textBuf, textLength );

	// copy the new text in, and add a \n
	memcpy( textBuf, text, len - 1 );
	textBuf[len - 1] = '\n';

	textLength += len;
}

/*
============
idCmdSystemLocal::AppendCommandText

Adds command text at the end of the buffer, does NOT add a final \n
============
*/
void idCmdSystemLocal::AppendCommandText( const char *text ) {
	const int len = strlen( text );
	if ( textLength + len >= MAX_CMD_BUFFER ) {
		common->Printf( "idCmdSystemLocal::AppendText: buffer overflow\n" );
		return;
	}

	memcpy( textBuf + textLength, text, len );
	textLength += len;
}

/*
============
idCmdSystemLocal::BufferCommandText
============
*/
void idCmdSystemLocal::BufferCommandText(
	cmdExecution_t exec, const char *text ) {
	switch ( exec ) {
		case CMD_EXEC_NOW: {
			ExecuteCommandText( text );
			break;
		}
		case CMD_EXEC_INSERT: {
			InsertCommandText( text );
			break;
		}
		case CMD_EXEC_APPEND: {
			AppendCommandText( text );
			break;
		}
		default: {
			common->FatalError(
				"idCmdSystemLocal::BufferCommandText: bad exec type" );
		}
	}
}

/*
============
idCmdSystemLocal::BufferCommandArgs
============
*/
void idCmdSystemLocal::BufferCommandArgs(
	cmdExecution_t exec, const idCmdArgs &args ) {
	switch ( exec ) {
		case CMD_EXEC_NOW: {
			ExecuteTokenizedString( args );
			break;
		}
		case CMD_EXEC_APPEND: {
			AppendCommandText( "_execTokenized\n" );
			tokenizedCmds.Append( args );
			break;
		}
		default: {
			common->FatalError(
				"idCmdSystemLocal::BufferCommandArgs: bad exec type" );
		}
	}
}

/*
============
idCmdSystemLocal::LineLength

Length of the first command in the buffer. Commands end at a line break or at a
semicolon outside quotes.
============
*/
int idCmdSystemLocal::LineLength() const {
	bool quoted = false;

	for ( int i = 0; i < textLength; i++ ) {
		const char c = textBuf[i];

		if ( c == '"' ) {
			quoted = !quoted;
		}
		if ( c == '\n' || c == '\r' || ( c == ';' && !quoted ) ) {
			return i;
		}
	}

	return textLength;
}

/*
============
idCmdSystemLocal::ExecuteCommandBuffer
============
*/
void idCmdSystemLocal::ExecuteCommandBuffer() {
	while ( textLength ) {
		if ( wait ) {
			// skip out while text still remains in buffer, leaving it for next
			// frame
			wait--;
			break;
		}

		const int length = LineLength();
		textBuf[length] = '\0';

		// the marker is only text, so anyone can type it
		idCmdArgs args;
		if ( idStr::Cmp( textBuf, "_execTokenized" ) != 0 ) {
			args.TokenizeString( textBuf, false );
		} else if ( tokenizedCmds.Num() ) {
			args = tokenizedCmds[0];
			tokenizedCmds.RemoveIndex( 0 );
		}

		// delete the text from the command buffer and move remaining commands
		// down. this is necessary because commands (exec) can insert data at
		// the beginning of the text buffer
		const int used = std::min( length + 1, textLength );
		textLength -= used;
		memmove( textBuf, textBuf + used, textLength );

		// execute the command line that we have already tokenized
		ExecuteTokenizedString( args );
	}
}

/*
============
idCmdSystemLocal::ArgCompletion_FolderExtension
============
*/
void idCmdSystemLocal::ArgCompletion_FolderExtension( const idCmdArgs &args,
	void ( *callback )( const char *s ), const char *folder, int stripFolder,
	... ) {
	int         i;
	idStr       string;
	const char *extension;
	va_list     argPtr;

	string = args.Argv( 0 );
	string += " ";
	string += args.Argv( 1 );

	if ( string.Icmp( completionString ) != 0 ) {
		idStr       parm, path;
		idFileList *names;

		completionString = string;
		completionParms.Clear();

		parm = args.Argv( 1 );
		parm.ExtractFilePath( path );
		if ( stripFolder || path.Length() == 0 ) {
			path = folder + path;
		}
		path.StripTrailing( '/' );

		// list folders
		names = fileSystem->ListFiles( path, "/", true, true );
		for ( i = 0; i < names->GetNumFiles(); i++ ) {
			idStr name = names->GetFile( i );
			if ( stripFolder ) {
				name.Strip( folder );
			} else {
				name.Strip( "/" );
			}
			name = args.Argv( 0 ) + ( " " + name ) + "/";
			completionParms.Append( name );
		}
		fileSystem->FreeFileList( names );

		// list files
		va_start( argPtr, stripFolder );
		for ( extension = va_arg( argPtr, const char * ); extension;
			extension = va_arg( argPtr, const char * ) ) {
			names = fileSystem->ListFiles( path, extension, true, true );
			for ( i = 0; i < names->GetNumFiles(); i++ ) {
				idStr name = names->GetFile( i );
				if ( stripFolder ) {
					name.Strip( folder );
				} else {
					name.Strip( "/" );
				}
				name = args.Argv( 0 ) + ( " " + name );
				completionParms.Append( name );
			}
			fileSystem->FreeFileList( names );
		}
		va_end( argPtr );
	}
	for ( i = 0; i < completionParms.Num(); i++ ) {
		callback( completionParms[i] );
	}
}

/*
============
idCmdSystemLocal::ArgCompletion_DeclName
============
*/
void idCmdSystemLocal::ArgCompletion_DeclName(
	const idCmdArgs &args, void ( *callback )( const char *s ), int type ) {
	int i, num;

	if ( declManager == nullptr ) {
		return;
	}
	num = declManager->GetNumDecls( (declType_t)type );
	for ( i = 0; i < num; i++ ) {
		callback( idStr( args.Argv( 0 ) ) + " "
			+ declManager->DeclByIndex( (declType_t)type, i, false )
				->GetName() );
	}
}

/*
============
idCmdSystemLocal::SetupReloadEngine
============
*/
void idCmdSystemLocal::SetupReloadEngine( const idCmdArgs &args ) {
	BufferCommandText( CMD_EXEC_APPEND, "reloadEngine\n" );
	postReload = args;
}

/*
============
idCmdSystemLocal::PostReloadEngine
============
*/
bool idCmdSystemLocal::PostReloadEngine() {
	if ( !postReload.Argc() ) {
		return false;
	}
	BufferCommandArgs( CMD_EXEC_APPEND, postReload );
	postReload.Clear();
	return true;
}
