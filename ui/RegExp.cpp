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

#include "RegExp.h"
#include "DeviceContext.h"
#include "Window.h"
#include "UserInterfaceLocal.h"

/*
================
HasType

Whether a variable can hold what a register of the type has
================
*/
static bool HasType( const idWinVar *var, idRegister::REGTYPE type ) {
	switch ( type ) {
		case idRegister::VEC4: return dynamic_cast<const idWinVec4 *>( var );
		case idRegister::FLOAT: return dynamic_cast<const idWinFloat *>( var );
		case idRegister::BOOL: return dynamic_cast<const idWinBool *>( var );
		case idRegister::INT: return dynamic_cast<const idWinInt *>( var );
		case idRegister::STRING: return dynamic_cast<const idWinStr *>( var );
		case idRegister::VEC2: return dynamic_cast<const idWinVec2 *>( var );
		case idRegister::VEC3: return dynamic_cast<const idWinVec3 *>( var );
		case idRegister::RECTANGLE:
			return dynamic_cast<const idWinRectangle *>( var );
		default: return false;
	}
}

/*
================
idRegister::NumRegs
================
*/
int idRegister::NumRegs( REGTYPE type ) {
	static constexpr int counts[NUMTYPES] = { 4, 1, 1, 1, 0, 2, 3, 4 };
	return counts[type];
}

/*
================
idRegister::idRegister
================
*/
idRegister::idRegister( const char *name, REGTYPE type, idWinVar *var )
	: name( name ), enabled( type != STRING ), type( type ), var( var ) {}

/*
================
idRegister::IsActive

A variable that is bound to the state of the gui follows that, one that a
script has set stays as it is.
================
*/
bool idRegister::IsActive() const {
	return enabled && !var->GetDict() && var->GetEval();
}

/*
====================
idRegister::SetToRegs
====================
*/
void idRegister::SetToRegs( float *registers ) const {
	if ( !IsActive() ) {
		return;
	}

	idVec4 v = vec4_origin;

	switch ( type ) {
		case VEC4: v = *static_cast<const idWinVec4 *>( var ); break;
		case RECTANGLE: {
			const idRectangle &rect =
				*static_cast<const idWinRectangle *>( var );
			v = rect.ToVec4();
			break;
		}
		case VEC2: {
			const idVec2 &v2 = *static_cast<const idWinVec2 *>( var );
			v.Set( v2.x, v2.y, 0.0f, 0.0f );
			break;
		}
		case VEC3: {
			const idVec3 &v3 = *static_cast<const idWinVec3 *>( var );
			v.Set( v3.x, v3.y, v3.z, 0.0f );
			break;
		}
		case FLOAT:
		case INT:
		case BOOL: v.x = var->x(); break;
		default: common->FatalError( "idRegister::SetToRegs: bad reg type" );
	}

	for ( int i = 0; i < NumRegs( type ); i++ ) {
		registers[regs[i]] = v[i];
	}
}

/*
=================
idRegister::GetFromRegs
=================
*/
void idRegister::GetFromRegs( const float *registers ) const {
	if ( !IsActive() ) {
		return;
	}

	idVec4 v = vec4_origin;

	for ( int i = 0; i < NumRegs( type ); i++ ) {
		v[i] = registers[regs[i]];
	}

	switch ( type ) {
		case VEC4: *static_cast<idWinVec4 *>( var ) = v; break;
		case RECTANGLE: *static_cast<idWinRectangle *>( var ) = v; break;
		case VEC2: *static_cast<idWinVec2 *>( var ) = v.ToVec2(); break;
		case VEC3: *static_cast<idWinVec3 *>( var ) = v.ToVec3(); break;
		case FLOAT: *static_cast<idWinFloat *>( var ) = v.x; break;
		case INT: *static_cast<idWinInt *>( var ) = (int)v.x; break;
		case BOOL: *static_cast<idWinBool *>( var ) = ( v.x != 0.0f ); break;
		default: common->FatalError( "idRegister::GetFromRegs: bad reg type" );
	}
}

/*
=================
idRegister::WriteToSaveGame
=================
*/
void idRegister::WriteToSaveGame( idFile *savefile ) const {
	savefile->WriteBool( enabled );
	savefile->WriteShort( type );
	savefile->WriteInt( NumRegs( type ) );
	for ( const unsigned short reg : regs ) {
		savefile->WriteUnsignedShort( reg );
	}
	savefile->WriteString( name );

	var->WriteToSaveGame( savefile );
}

/*
================
idRegister::ReadFromSaveGame

The gui has been parsed already, so all but the values is only there to see
that it is still the same one.
================
*/
void idRegister::ReadFromSaveGame( idFile *savefile ) {
	short          savedType;
	int            savedCount;
	unsigned short savedReg;
	idStr          savedName;

	savefile->ReadBool( enabled );
	savefile->ReadShort( savedType );
	savefile->ReadInt( savedCount );
	for ( int i = 0; i < 4; i++ ) {
		savefile->ReadUnsignedShort( savedReg );
	}
	savefile->ReadString( savedName );

	if ( savedType != type || savedName.Icmp( name ) != 0 ) {
		common->Error( "The save has the variable '%s' where the gui has '%s'",
			savedName.c_str(), name.c_str() );
	}

	var->ReadFromSaveGame( savefile );
}

/*
====================
idRegisterList::idRegisterList
====================
*/
idRegisterList::idRegisterList() {
	regs.SetGranularity( 4 );
	regHash.SetGranularity( 4 );
	regHash.Clear( 32, 4 );
}

/*
====================
idRegisterList::~idRegisterList
====================
*/
idRegisterList::~idRegisterList() {
	regs.DeleteContents( true );
}

/*
====================
idRegisterList::AddReg
====================
*/
void idRegisterList::AddReg( const char *name, idRegister::REGTYPE type,
	idParser *src, idWindow *win, idWinVar *var ) {
	idRegister *reg = FindReg( name );

	// the last definition counts
	if ( reg ) {
		*reg = idRegister( name, type, var );
	} else {
		reg = new idRegister( name, type, var );
		regHash.Add( regHash.GenerateKey( name, false ), regs.Append( reg ) );
	}

	if ( !HasType( var, type ) ) {
		src->Warning( "'%s' has been defined with another type", name );
		reg->Enable( false );
	}

	if ( type == idRegister::STRING ) {
		idToken token;

		if ( src->ReadToken( &token ) ) {
			var->Init( common->GetLanguageDict()->GetString( token ), win );
		}
		return;
	}

	const int numRegs = idRegister::NumRegs( type );
	for ( int i = 0; i < numRegs; i++ ) {
		reg->regs[i] = win->ParseExpression( src );
		if ( i < numRegs - 1 ) {
			src->ExpectTokenString( "," );
		}
	}
}

/*
====================
idRegisterList::GetFromRegs
====================
*/
void idRegisterList::GetFromRegs( const float *registers ) {
	for ( int i = 0; i < regs.Num(); i++ ) {
		regs[i]->GetFromRegs( registers );
	}
}

/*
====================
idRegisterList::SetToRegs
====================
*/
void idRegisterList::SetToRegs( float *registers ) {
	for ( int i = 0; i < regs.Num(); i++ ) {
		regs[i]->SetToRegs( registers );
	}
}

/*
====================
idRegisterList::FindReg
====================
*/
idRegister *idRegisterList::FindReg( const char *name ) {
	int hash = regHash.GenerateKey( name, false );
	for ( int i = regHash.First( hash ); i != -1; i = regHash.Next( i ) ) {
		if ( regs[i]->name.Icmp( name ) == 0 ) {
			return regs[i];
		}
	}
	return nullptr;
}

/*
====================
idRegisterList::Reset
====================
*/
void idRegisterList::Reset() {
	regs.DeleteContents( true );
	regHash.Clear();
}

/*
=====================
idRegisterList::WriteToSaveGame
=====================
*/
void idRegisterList::WriteToSaveGame( idFile *savefile ) {
	savefile->WriteInt( regs.Num() );

	for ( int i = 0; i < regs.Num(); i++ ) {
		regs[i]->WriteToSaveGame( savefile );
	}
}

/*
====================
idRegisterList::ReadFromSaveGame
====================
*/
void idRegisterList::ReadFromSaveGame( idFile *savefile ) {
	int num;

	savefile->ReadInt( num );
	if ( num != regs.Num() ) {
		common->Error(
			"The save has %i variables where the gui has %i", num, regs.Num() );
	}

	for ( int i = 0; i < num; i++ ) {
		regs[i]->ReadFromSaveGame( savefile );
	}
}
