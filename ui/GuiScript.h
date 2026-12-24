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
#pragma once

#include "Winvar.h"

#include <memory>
#include <vector>

class idGuiScriptList;

// A parameter: a value of its own, or a variable of a window
struct idGSWinVar {
	idWinVar                 *var = nullptr;
	std::unique_ptr<idWinVar> own;

	void Own( std::unique_ptr<idWinVar> value ) {
		own = std::move( value );
		var = own.get();
	}
	void Refer( idWinVar *other ) {
		var = other;
		own = nullptr;
	}
};

using guiParms_t = std::vector<idGSWinVar>;
using guiHandler_t = void ( * )( idWindow *window, guiParms_t &parms );

// A command with its parameters, or a condition with a script for each case
class idGuiScript {
	friend class idGuiScriptList;
	friend class idWindow;

public:
	idGuiScript();
	~idGuiScript();

	bool Parse( idParser *src );
	void Execute( idWindow *win ) {
		if ( handler ) {
			handler( win, parms );
		}
	}
	void FixupParms( idWindow *win );
	size_t Size() {
		size_t sz = sizeof( *this );
		for ( const idGSWinVar &parm : parms ) {
			sz += parm.var->Size();
		}
		return sz;
	}

	void WriteToSaveGame( idFile *savefile );
	void ReadFromSaveGame( idFile *savefile );

private:
	void FixupSet( idWindow *win );
	void FixupTransition( idWindow *win );

	int                              conditionReg = -1;
	std::unique_ptr<idGuiScriptList> ifList;
	std::unique_ptr<idGuiScriptList> elseList;
	guiParms_t                       parms;
	guiHandler_t                     handler = nullptr;
};

// The commands of one event, run in order.
class idGuiScriptList {
public:
	void Execute( idWindow *win );
	void Append( std::unique_ptr<idGuiScript> gs ) {
		list.push_back( std::move( gs ) );
	}
	size_t Size() {
		size_t sz = sizeof( *this );
		for ( const auto &script : list ) {
			sz += script->Size();
		}
		return sz;
	}
	void FixupParms( idWindow *win );

	void WriteToSaveGame( idFile *savefile );
	void ReadFromSaveGame( idFile *savefile );

private:
	std::vector<std::unique_ptr<idGuiScript>> list;
};
