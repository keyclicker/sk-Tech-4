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

/*
==============================================================================

    Registers

    A variable of a window can be given by an expression. Its register says
    which registers of the evaluated window hold the components, and copies
    them between the two.

==============================================================================
*/

class idWindow;
class idWinVar;

class idRegister {
public:
	enum REGTYPE {
		VEC4 = 0,
		FLOAT,
		BOOL,
		INT,
		STRING,
		VEC2,
		VEC3,
		RECTANGLE,
		NUMTYPES
	};

	idRegister( const char *name, REGTYPE type, idWinVar *var );

	// how many registers a variable of the type takes
	static int NumRegs( REGTYPE type );

	void SetToRegs( float *registers ) const;
	void GetFromRegs( const float *registers ) const;

	// a disabled one leaves the variable alone
	void Enable( bool b ) { enabled = b; }

	void WriteToSaveGame( idFile *savefile ) const;
	void ReadFromSaveGame( idFile *savefile );

	idStr          name;
	unsigned short regs[4] = {};

private:
	bool IsActive() const;

	bool      enabled;
	REGTYPE   type;
	idWinVar *var;
};

// The registers of one window.
class idRegisterList {
public:
	idRegisterList();
	~idRegisterList();

	// Parse the expressions, or the text, that a variable is given by.
	void AddReg( const char *name, idRegister::REGTYPE type, idParser *src,
		idWindow *win, idWinVar *var );

	idRegister *FindReg( const char *name );
	void SetToRegs( float *registers );
	void GetFromRegs( const float *registers );
	void Reset();

	void WriteToSaveGame( idFile *savefile );
	void ReadFromSaveGame( idFile *savefile );

private:
	idList<idRegister *> regs;
	idHashIndex          regHash;
};
