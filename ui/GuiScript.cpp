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

#include "Window.h"
#include "Winvar.h"
#include "GuiScript.h"
#include "UserInterfaceLocal.h"

/*
=========================
ParmString

The text of a parameter, or null if it is not a string. Parameters start as
strings, some are replaced with variables of the gui.
=========================
*/
static const idWinStr *ParmString( const guiParms_t &parms, size_t index ) {
	if ( index >= parms.size() ) {
		return nullptr;
	}
	return dynamic_cast<const idWinStr *>( parms[index].var );
}

/*
=========================
ParmFloat
=========================
*/
static float ParmFloat( const guiParms_t &parms, size_t index ) {
	const idWinStr *parm = ParmString( parms, index );
	return parm ? atof( *parm ) : 0.0f;
}

/*
=========================
Script_Set

set <variable> <value>
set cmd <command> [arguments]
=========================
*/
static void Script_Set( idWindow *window, guiParms_t &parms ) {
	const idWinStr *dest = ParmString( parms, 0 );

	if ( dest && idStr::Icmp( *dest, "cmd" ) == 0 ) {
		idStr command = parms[1].var->c_str();

		for ( size_t i = 2; i < parms.size(); i++ ) {
			command += " \"";
			command += parms[i].var->c_str();
			command += "\"";
		}
		window->AddCommand( command );
		return;
	}

	parms[0].var->Set( parms[1].var->c_str() );
	parms[0].var->SetEval( false );
}

/*
=========================
Script_SetFocus
=========================
*/
static void Script_SetFocus( idWindow *window, guiParms_t &parms ) {
	const idWinStr *name = ParmString( parms, 0 );

	if ( name ) {
		const drawWin_t win =
			window->GetGui()->GetDesktop()->FindChildByName( *name );
		if ( win.win ) {
			window->SetFocus( win.win );
		}
	}
}

/*
=========================
Script_ShowCursor
=========================
*/
static void Script_ShowCursor( idWindow *window, guiParms_t &parms ) {
	const idWinStr *show = ParmString( parms, 0 );

	if ( show ) {
		if ( atoi( *show ) ) {
			window->GetGui()->GetDesktop()->ClearFlag( WIN_NOCURSOR );
		} else {
			window->GetGui()->GetDesktop()->SetFlag( WIN_NOCURSOR );
		}
	}
}

/*
=========================
Script_RunScript

 run scripts must come after any set cmd set's in the script
=========================
*/
static void Script_RunScript( idWindow *window, guiParms_t &parms ) {
	const idWinStr *name = ParmString( parms, 0 );

	if ( name ) {
		window->cmd += " ; runScript ";
		window->cmd += name->c_str();
	}
}

/*
=========================
Script_LocalSound
=========================
*/
static void Script_LocalSound( idWindow *window, guiParms_t &parms ) {
	const idWinStr *name = ParmString( parms, 0 );

	if ( name ) {
		session->sw->PlayShaderDirectly( *name );
	}
}

/*
=========================
Script_EvalRegs
=========================
*/
static void Script_EvalRegs( idWindow *window, guiParms_t &parms ) {
	window->EvalRegs( -1, true );
}

/*
=========================
Script_EndGame
=========================
*/
static void Script_EndGame( idWindow *window, guiParms_t &parms ) {
	cvarSystem->SetCVarBool( "g_nightmare", true );
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "disconnect\n" );
}

/*
=========================
Script_ResetTime

resetTime [window] [time]
=========================
*/
static void Script_ResetTime( idWindow *window, guiParms_t &parms ) {
	if ( parms.size() > 1 ) {
		const idWinStr *name = ParmString( parms, 0 );
		drawWin_t       win;

		if ( name ) {
			win = window->GetGui()->GetDesktop()->FindChildByName( *name );
		}
		if ( win.win ) {
			window = win.win;
		}
	}

	window->ResetTime(
		parms.empty() ? 0 : ParmFloat( parms, parms.size() - 1 ) );
	window->EvalRegs( -1, true );
}

/*
=========================
Script_ResetCinematics
=========================
*/
static void Script_ResetCinematics( idWindow *window, guiParms_t &parms ) {
	window->ResetCinematics();
}

/*
=========================
Script_Transition

transition <variable> <from> <to> <time> [accel] [decel]
=========================
*/
static void Script_Transition( idWindow *window, guiParms_t &parms ) {
	idWinVar        *dest = parms[0].var;
	const idWinVec4 *from = dynamic_cast<idWinVec4 *>( parms[1].var );
	const idWinVec4 *to = dynamic_cast<idWinVec4 *>( parms[2].var );
	const idWinStr  *time = ParmString( parms, 3 );

	if ( !idWindow::CanTransition( dest ) || !from || !to || !time ) {
		common->Warning( "Bad transition in gui %s in window %s\n",
			window->GetGui()->GetSourceFile(), window->GetName() );
		return;
	}

	dest->SetEval( false );
	window->AddTransition( dest, *from, *to, atoi( *time ),
		ParmFloat( parms, 4 ), ParmFloat( parms, 5 ) );
	window->StartTransition();
}

struct guiCommandDef_t {
	const char  *name;
	guiHandler_t handler;
	size_t       minParms;
	size_t       maxParms;
};

static const guiCommandDef_t commandList[] = {
	{ "set", Script_Set, 2, 999 },
	{ "setFocus", Script_SetFocus, 1, 1 },
	{ "endGame", Script_EndGame, 0, 0 },
	{ "resetTime", Script_ResetTime, 0, 2 },
	{ "showCursor", Script_ShowCursor, 1, 1 },
	{ "resetCinematics", Script_ResetCinematics, 0, 2 },
	{ "transition", Script_Transition, 4, 6 },
	{ "localSound", Script_LocalSound, 1, 1 },
	{ "runScript", Script_RunScript, 1, 1 },
	{ "evalRegs", Script_EvalRegs, 0, 0 },
};

/*
=========================
idGuiScript::idGuiScript
=========================
*/
idGuiScript::idGuiScript() = default;

/*
=========================
idGuiScript::~idGuiScript
=========================
*/
idGuiScript::~idGuiScript() = default;

/*
=========================
idGuiScript::WriteToSaveGame
=========================
*/
void idGuiScript::WriteToSaveGame( idFile *savefile ) {
	if ( ifList ) {
		ifList->WriteToSaveGame( savefile );
	}
	if ( elseList ) {
		elseList->WriteToSaveGame( savefile );
	}

	savefile->WriteInt( conditionReg );

	for ( const idGSWinVar &parm : parms ) {
		if ( parm.own ) {
			parm.var->WriteToSaveGame( savefile );
		}
	}
}

/*
=========================
idGuiScript::ReadFromSaveGame
=========================
*/
void idGuiScript::ReadFromSaveGame( idFile *savefile ) {
	int savedReg;

	if ( ifList ) {
		ifList->ReadFromSaveGame( savefile );
	}
	if ( elseList ) {
		elseList->ReadFromSaveGame( savefile );
	}

	// the parsed gui knows better
	savefile->ReadInt( savedReg );

	for ( const idGSWinVar &parm : parms ) {
		if ( parm.own ) {
			parm.var->ReadFromSaveGame( savefile );
		}
	}
}

/*
=========================
idGuiScript::Parse

A command, its parameters and a ;
=========================
*/
bool idGuiScript::Parse( idParser *src ) {
	const guiCommandDef_t *command = nullptr;
	idToken                token;

	if ( !src->ReadToken( &token ) ) {
		src->Error( "Unexpected end of file" );
		return false;
	}

	for ( const guiCommandDef_t &def : commandList ) {
		if ( idStr::Icmp( token, def.name ) == 0 ) {
			command = &def;
			break;
		}
	}
	if ( !command ) {
		src->Error( "Unknown script call %s", token.c_str() );
	}

	// all parms are read as idWinStr's but will be fixed up later to be
	// proper types
	while ( true ) {
		if ( !src->ReadToken( &token ) ) {
			src->Error( "Unexpected end of file" );
			return false;
		}

		if ( token == ";" ) {
			break;
		}
		if ( token == "}" ) {
			src->UnreadToken( &token );
			break;
		}

		auto str = std::make_unique<idWinStr>();
		*str = token;
		parms.emplace_back().Own( std::move( str ) );
	}

	if ( !command ) {
		return true;
	}

	if ( parms.size() < command->minParms
		|| parms.size() > command->maxParms ) {
		src->Error(
			"incorrect number of parameters for script %s", command->name );
	}

	// The handlers count on their parameters, and ignore what is too much: the
	// next command, where a gui forgot the semicolon
	if ( parms.size() >= command->minParms ) {
		handler = command->handler;
	}
	return true;
}

/*
=========================
idGuiScriptList::Execute
=========================
*/
void idGuiScriptList::Execute( idWindow *win ) {
	for ( const auto &script : list ) {
		if ( script->conditionReg >= 0 && win->HasOps() ) {
			if ( win->EvalRegs( script->conditionReg ) != 0.0f ) {
				win->RunScriptList( script->ifList.get() );
			} else {
				win->RunScriptList( script->elseList.get() );
			}
		}
		script->Execute( win );
	}
}

/*
=========================
PrecacheSounds

Load the sounds of "play <...>" in a command.
=========================
*/
static void PrecacheSounds( const char *command ) {
	idToken  token;
	idParser parser( LEXFL_NOSTRINGCONCAT | LEXFL_ALLOWMULTICHARLITERALS
		| LEXFL_ALLOWBACKSLASHSTRINGCONCAT );
	parser.LoadMemory( command, strlen( command ), "command" );

	while ( parser.ReadToken( &token ) ) {
		if ( token.Icmp( "play" ) == 0 && parser.ReadToken( &token )
			&& token.Length() ) {
			declManager->FindSound( token.c_str() );
		}
	}
}

/*
=========================
idGuiScript::FixupSet
=========================
*/
void idGuiScript::FixupSet( idWindow *win ) {
	const idStr destName = parms[0].var->c_str();
	idWinVar   *dest = win->GetWinVarByName( destName, true );
	bool        isCommand = false;

	if ( dest ) {
		parms[0].Refer( dest );
	} else {
		isCommand = destName.Icmp( "cmd" ) == 0;
	}
	const bool isBackground = dynamic_cast<idWinBackground *>( dest );

	for ( size_t i = 1; i < parms.size(); i++ ) {
		const idStr value = parms[i].var->c_str();

		if ( value.Icmpn( VAR_GUIPREFIX, VAR_GUIPREFIX_LEN ) == 0 ) {
			// always use a string here, no point using a float if it is one
			auto *var = new idWinStr();
			var->Init( value, win );
			win->AddDefinedVar( var );
			parms[i].Refer( var );
		} else if ( value[0] == '$' ) {
			// dont include the $ when asking for variable
			idWinVar *var = win->GetGui()->GetDesktop()->GetWinVarByName(
				value.c_str() + 1, true );
			if ( var ) {
				parms[i].Refer( var );
			}
		} else if ( value.Cmpn( STRTABLE_ID, STRTABLE_ID_LENGTH ) == 0 ) {
			parms[i].var->Set( common->GetLanguageDict()->GetString( value ) );
		} else if ( isBackground ) {
			declManager->FindMaterial( value )->SetSort( SS_GUI );
		} else if ( isCommand ) {
			PrecacheSounds( value );
		}
	}
}

/*
=========================
idGuiScript::FixupTransition

Variables for the two ends are read here, once.
=========================
*/
void idGuiScript::FixupTransition( idWindow *win ) {
	const idStr destName = parms[0].var->c_str();
	drawWin_t   destOwner;
	idWinVar   *dest = win->GetWinVarByName( destName, true, &destOwner );

	if ( dest ) {
		parms[0].Refer( dest );
	} else {
		common->Warning( "Window %s in gui %s: a transition does not have a "
						 "valid destination var %s",
			win->GetName(), win->GetGui()->GetSourceFile(), destName.c_str() );
	}

	for ( int i = 1; i < 3; i++ ) {
		const idStr value = parms[i].var->c_str();
		auto        end = std::make_unique<idWinVec4>();
		drawWin_t   owner;
		idWinVar   *var = nullptr;

		if ( value[0] == '$' ) {
			var = win->GetWinVarByName( value.c_str() + 1, true, &owner );
		}

		idWindow *ownerParent = owner.GetParent();
		idWindow *destParent = destOwner.GetParent();

		if ( !var ) {
			end->Set( value );
		} else if ( ownerParent && destParent
			&& var == owner.GetWinVarByName( "rect" ) ) {
			// bring the rectangle of the other window to where this one is
			idRectangle rect = *static_cast<idWinRectangle *>( var );
			ownerParent->ClientToScreen( &rect );
			destParent->ScreenToClient( &rect );
			*end = rect.ToVec4();
		} else {
			end->Set( var->c_str() );
		}

		parms[i].Own( std::move( end ) );
	}
}

/*
=========================
idGuiScript::FixupParms

Replace the names of variables once all windows are there.
=========================
*/
void idGuiScript::FixupParms( idWindow *win ) {
	if ( handler == Script_Set ) {
		FixupSet( win );
	} else if ( handler == Script_Transition ) {
		FixupTransition( win );
	} else {
		for ( const idGSWinVar &parm : parms ) {
			const idStr value = parm.var->c_str();
			parm.var->Init( value, win );
		}
	}
}

/*
=========================
idGuiScriptList::FixupParms
=========================
*/
void idGuiScriptList::FixupParms( idWindow *win ) {
	for ( const auto &script : list ) {
		script->FixupParms( win );
		if ( script->ifList ) {
			script->ifList->FixupParms( win );
		}
		if ( script->elseList ) {
			script->elseList->FixupParms( win );
		}
	}
}

/*
=========================
idGuiScriptList::WriteToSaveGame
=========================
*/
void idGuiScriptList::WriteToSaveGame( idFile *savefile ) {
	for ( const auto &script : list ) {
		script->WriteToSaveGame( savefile );
	}
}

/*
=========================
idGuiScriptList::ReadFromSaveGame
=========================
*/
void idGuiScriptList::ReadFromSaveGame( idFile *savefile ) {
	for ( const auto &script : list ) {
		script->ReadFromSaveGame( savefile );
	}
}
