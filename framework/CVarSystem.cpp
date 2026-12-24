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
#include <climits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

idCVar *idCVar::staticVars = nullptr;

/*
==============================================================================

    idInternalCVar

==============================================================================
*/

class idInternalCVar : public idCVar {
	friend class idCVarSystemLocal;

public:
	idInternalCVar( const char *newName, const char *newValue, int newFlags );
	idInternalCVar( const idCVar *cvar );

	void Update( const idCVar *cvar );
	void UpdateValue();
	void UpdateCheat();
	void Set( const char *newValue, bool force, bool fromServer );

private:
	idStr nameString;        // name
	idStr resetString;       // resetting will change to this value
	idStr valueString;       // value
	idStr descriptionString; // description

	// the valid values, and the null terminated list of them in valueStrings
	std::vector<idStr>        valueNames;
	std::vector<const char *> valueList;

	void CopyValueStrings( const char **strings );
	void UpdateBool();
	void UpdateInteger();
	void UpdateFloat();
	void UpdateString();

	void InternalSetString( const char *newValue ) override;
	virtual void InternalServerSetString( const char *newValue );
	void InternalSetBool( const bool newValue ) override;
	void InternalSetInteger( const int newValue ) override;
	void InternalSetFloat( const float newValue ) override;
};

/*
============
FloatToInteger

Cuts off the fraction. A number no int can hold gives the nearest one.
============
*/
static int FloatToInteger( float f ) {
	if ( f != f ) {
		return 0;
	}

	const double number = f;
	return (int)std::clamp( number, (double)INT_MIN, (double)INT_MAX );
}

/*
============
idInternalCVar::idInternalCVar
============
*/
idInternalCVar::idInternalCVar(
	const char *newName, const char *newValue, int newFlags ) {
	nameString = newName;
	name = nameString.c_str();
	valueString = newValue;
	value = valueString.c_str();
	resetString = newValue;
	descriptionString = "";
	description = descriptionString.c_str();
	flags = ( newFlags & ~CVAR_STATIC ) | CVAR_MODIFIED;
	valueMin = 1;
	valueMax = -1;
	valueStrings = nullptr;
	valueCompletion = nullptr;
	UpdateValue();
	UpdateCheat();
	internalVar = this;
}

/*
============
idInternalCVar::idInternalCVar
============
*/
idInternalCVar::idInternalCVar( const idCVar *cvar ) {
	nameString = cvar->GetName();
	name = nameString.c_str();
	valueString = cvar->GetString();
	value = valueString.c_str();
	resetString = cvar->GetString();
	descriptionString = cvar->GetDescription();
	description = descriptionString.c_str();
	flags = cvar->GetFlags() | CVAR_MODIFIED;
	valueMin = cvar->GetMinValue();
	valueMax = cvar->GetMaxValue();
	CopyValueStrings( cvar->GetValueStrings() );
	valueCompletion = cvar->GetValueCompletion();
	UpdateValue();
	UpdateCheat();
	internalVar = this;
}

/*
============
idInternalCVar::CopyValueStrings
============
*/
void idInternalCVar::CopyValueStrings( const char **strings ) {
	valueNames.clear();
	valueList.clear();
	valueStrings = nullptr;

	if ( !strings ) {
		return;
	}

	for ( int i = 0; strings[i]; i++ ) {
		valueNames.emplace_back( strings[i] );
	}

	for ( const idStr &valueName : valueNames ) {
		valueList.push_back( valueName.c_str() );
	}
	valueList.push_back( nullptr );

	valueStrings = valueList.data();
}

/*
============
idInternalCVar::Update
============
*/
void idInternalCVar::Update( const idCVar *cvar ) {
	// if this is a statically declared variable
	if ( cvar->GetFlags() & CVAR_STATIC ) {
		if ( flags & CVAR_STATIC ) {
			// the code has more than one static declaration of the same
			// variable, make sure they have the same properties
			if ( resetString.Icmp( cvar->GetString() ) != 0 ) {
				common->Warning( "CVar '%s' declared multiple times with "
								 "different initial value",
					nameString.c_str() );
			}
			if ( ( flags & ( CVAR_BOOL | CVAR_INTEGER | CVAR_FLOAT ) )
				!= ( cvar->GetFlags()
					& ( CVAR_BOOL | CVAR_INTEGER | CVAR_FLOAT ) ) ) {
				common->Warning(
					"CVar '%s' declared multiple times with different type",
					nameString.c_str() );
			}
			if ( valueMin != cvar->GetMinValue()
				|| valueMax != cvar->GetMaxValue() ) {
				common->Warning( "CVar '%s' declared multiple times with "
								 "different minimum/maximum",
					nameString.c_str() );
			}
		}

		// the code is now specifying a variable that the user already set a
		// value for, take the new value as the reset value
		resetString = cvar->GetString();
		descriptionString = cvar->GetDescription();
		description = descriptionString.c_str();
		valueMin = cvar->GetMinValue();
		valueMax = cvar->GetMaxValue();
		CopyValueStrings( cvar->GetValueStrings() );
		valueCompletion = cvar->GetValueCompletion();
		UpdateValue();
		cvarSystem->SetModifiedFlags( cvar->GetFlags() );
	}

	flags |= cvar->GetFlags();

	UpdateCheat();

	// only allow one non-empty reset string without a warning
	if ( resetString.Length() == 0 ) {
		resetString = cvar->GetString();
	} else if ( cvar->GetString()[0]
		&& resetString.Cmp( cvar->GetString() ) != 0 ) {
		common->Warning(
			"cvar \"%s\" given initial values: \"%s\" and \"%s\"\n",
			nameString.c_str(), resetString.c_str(), cvar->GetString() );
	}
}

/*
============
idInternalCVar::UpdateValue

Reads the numbers from the string, and corrects a string the type or the range
of the variable doesn't allow.
============
*/
void idInternalCVar::UpdateValue() {
	if ( flags & CVAR_BOOL ) {
		UpdateBool();
	} else if ( flags & CVAR_INTEGER ) {
		UpdateInteger();
	} else if ( flags & CVAR_FLOAT ) {
		UpdateFloat();
	} else {
		UpdateString();
	}

	value = valueString.c_str();
}

/*
============
idInternalCVar::UpdateBool
============
*/
void idInternalCVar::UpdateBool() {
	const bool on = atoi( valueString ) != 0;

	integerValue = on;
	floatValue = on;

	if ( valueString != "0" && valueString != "1" ) {
		valueString = idStr( on );
	}
}

/*
============
idInternalCVar::UpdateInteger
============
*/
void idInternalCVar::UpdateInteger() {
	const int number = atoi( valueString );

	integerValue = number;
	if ( valueMin < valueMax ) {
		if ( number < valueMin ) {
			integerValue = FloatToInteger( valueMin );
		} else if ( number > valueMax ) {
			integerValue = FloatToInteger( valueMax );
		}
	}
	floatValue = (float)integerValue;

	valueString = idStr( integerValue );
}

/*
============
idInternalCVar::UpdateFloat
============
*/
void idInternalCVar::UpdateFloat() {
	const float number = (float)atof( valueString );

	floatValue = number;
	if ( valueMin < valueMax ) {
		floatValue = std::clamp( number, valueMin, valueMax );
	}
	integerValue = FloatToInteger( floatValue );

	// a number that is fine keeps the digits the user typed
	if ( floatValue != number || !valueString.IsNumeric() ) {
		valueString = idStr( floatValue );
	}
}

/*
============
idInternalCVar::UpdateString

A string from a list has its place in the list as a number, any other string is
read as a number.
============
*/
void idInternalCVar::UpdateString() {
	if ( !valueNames.empty() ) {
		const auto name = std::ranges::find_if( valueNames,
			[this]( const idStr &n ) { return n.Icmp( valueString ) == 0; } );

		integerValue = name != valueNames.end() ? name - valueNames.begin() : 0;
		floatValue = (float)integerValue;
		valueString = valueNames[integerValue];
		return;
	}

	// don't look for a number in a long text
	const bool isShort = valueString.Length() < 32;

	floatValue = isShort ? (float)atof( valueString ) : 0.0f;
	integerValue = FloatToInteger( floatValue );
}

/*
============
idInternalCVar::UpdateCheat
============
*/
void idInternalCVar::UpdateCheat() {
	// all variables are considered cheats except for a few types
	if ( flags
		& ( CVAR_NOCHEAT | CVAR_INIT | CVAR_ROM | CVAR_ARCHIVE | CVAR_USERINFO
			| CVAR_SERVERINFO | CVAR_NETWORKSYNC ) ) {
		flags &= ~CVAR_CHEAT;
	} else {
		flags |= CVAR_CHEAT;
	}
}

/*
============
idInternalCVar::Set
============
*/
void idInternalCVar::Set( const char *newValue, bool force, bool fromServer ) {
	if ( session && session->IsMultiplayer() && !fromServer ) {
		if ( ( flags & CVAR_NETWORKSYNC )
			&& idAsyncNetwork::client.IsActive() ) {
			common->Printf( "%s is a synced over the network and cannot be "
							"changed on a multiplayer client.\n",
				nameString.c_str() );
			return;
		}
		if ( ( flags & CVAR_CHEAT )
			&& !cvarSystem->GetCVarBool( "net_allowCheats" ) ) {
			common->Printf(
				"%s cannot be changed in multiplayer.\n", nameString.c_str() );
			return;
		}
	}

	if ( !newValue ) {
		newValue = resetString.c_str();
	}

	if ( !force ) {
		if ( flags & CVAR_ROM ) {
			common->Printf( "%s is read only.\n", nameString.c_str() );
			return;
		}

		if ( flags & CVAR_INIT ) {
			common->Printf( "%s is write protected.\n", nameString.c_str() );
			return;
		}
	}

	if ( valueString.Icmp( newValue ) == 0 ) {
		return;
	}

	valueString = newValue;
	value = valueString.c_str();
	UpdateValue();

	SetModified();
	cvarSystem->SetModifiedFlags( flags );
}

/*
============
idInternalCVar::InternalSetString
============
*/
void idInternalCVar::InternalSetString( const char *newValue ) {
	Set( newValue, true, false );
}

/*
===============
idInternalCVar::InternalServerSetString
===============
*/
void idInternalCVar::InternalServerSetString( const char *newValue ) {
	Set( newValue, true, true );
}

/*
============
idInternalCVar::InternalSetBool
============
*/
void idInternalCVar::InternalSetBool( const bool newValue ) {
	Set( idStr( newValue ), true, false );
}

/*
============
idInternalCVar::InternalSetInteger
============
*/
void idInternalCVar::InternalSetInteger( const int newValue ) {
	Set( idStr( newValue ), true, false );
}

/*
============
idInternalCVar::InternalSetFloat
============
*/
void idInternalCVar::InternalSetFloat( const float newValue ) {
	Set( idStr( newValue ), true, false );
}

/*
==============================================================================

    idCVarSystemLocal

==============================================================================
*/

class idCVarSystemLocal : public idCVarSystem {
public:
	idCVarSystemLocal();

	~idCVarSystemLocal() override = default;

	void Init() override;
	void Shutdown() override;
	bool IsInitialized() const override;

	void Register( idCVar *cvar ) override;

	idCVar *Find( const char *name ) override;

	void SetCVarString(
		const char *name, const char *value, int flags = 0 ) override;
	void SetCVarBool(
		const char *name, const bool value, int flags = 0 ) override;
	void SetCVarInteger(
		const char *name, const int value, int flags = 0 ) override;
	void SetCVarFloat(
		const char *name, const float value, int flags = 0 ) override;

	const char *GetCVarString( const char *name ) const override;
	bool GetCVarBool( const char *name ) const override;
	int GetCVarInteger( const char *name ) const override;
	float GetCVarFloat( const char *name ) const override;

	bool Command( const idCmdArgs &args ) override;

	void CommandCompletion( void ( *callback )( const char *s ) ) override;
	void ArgCompletion(
		const char *cmdString, void ( *callback )( const char *s ) ) override;

	void SetModifiedFlags( int flags ) override;
	int GetModifiedFlags() const override;
	void ClearModifiedFlags( int flags ) override;

	void ResetFlaggedVariables( int flags ) override;
	void RemoveFlaggedAutoCompletion( int flags ) override;
	void WriteFlaggedVariables(
		int flags, const char *setCmd, idFile *f ) const override;

	const idDict *MoveCVarsToDict( int flags ) const override;
	void SetCVarsFromDict( const idDict &dict ) override;

	void RegisterInternal( idCVar *cvar );
	idInternalCVar *FindInternal( const char *name ) const;
	void SetInternal( const char *name, const char *value, int flags );

private:
	bool        initialized;
	int         modifiedFlags;
	idHashIndex cvarHash; // indexes of cvars, by name

	std::vector<std::unique_ptr<idInternalCVar>> cvars;

	// use a static dictionary so MoveCVarsToDict can be used from game
	static idDict moveCVarsToDict;

	idInternalCVar *Add( std::unique_ptr<idInternalCVar> cvar );

	static void Toggle_f( const idCmdArgs &args );
	static void Set_f( const idCmdArgs &args );
	static void SetS_f( const idCmdArgs &args );
	static void SetU_f( const idCmdArgs &args );
	static void SetT_f( const idCmdArgs &args );
	static void SetA_f( const idCmdArgs &args );
	static void SetWithFlags( const idCmdArgs &args, int flags );
	static void Reset_f( const idCmdArgs &args );
	static void ListByFlags( const idCmdArgs &args, cvarFlags_t flags );
	static void List_f( const idCmdArgs &args );
	static void Restart_f( const idCmdArgs &args );
};

idCVarSystemLocal localCVarSystem;
idCVarSystem     *cvarSystem = &localCVarSystem;

idDict idCVarSystemLocal::moveCVarsToDict;

// the columns of listCvars
constexpr int NUM_COLUMNS = 77; // 78 - 1
constexpr int NUM_NAME_CHARS = 33;
constexpr int NUM_DESCRIPTION_CHARS = NUM_COLUMNS - NUM_NAME_CHARS;

#define FORMAT_STRING "%-32s "

/*
============
WrapText

Breaks the text into lines that fit the column, at a space or after one of
"/,\\", and in the middle of a word that is longer than the column.
============
*/
static idStr WrapText(
	std::string_view text, size_t columnWidth, const char *indent ) {
	std::string wrapped;

	while ( true ) {
		size_t length = std::min( text.find( '\n' ), text.size() );
		size_t next = length + 1;

		if ( length > columnWidth ) {
			const std::string_view line = text.substr( 0, columnWidth );
			const size_t           last = line.find_last_of( " /,\\" );

			if ( last == std::string_view::npos ) {
				length = next = columnWidth;
			} else {
				length = line[last] == ' ' ? last : last + 1;
				next = last + 1;
			}
		}

		wrapped += text.substr( 0, length );
		if ( next >= text.size() ) {
			break;
		}

		wrapped += indent;
		text.remove_prefix( next );
	}

	return wrapped.c_str();
}

/*
============
idCVarSystemLocal::FindInternal
============
*/
idInternalCVar *idCVarSystemLocal::FindInternal( const char *name ) const {
	int hash = cvarHash.GenerateKey( name, false );
	for ( int i = cvarHash.First( hash ); i != -1; i = cvarHash.Next( i ) ) {
		if ( cvars[i]->nameString.Icmp( name ) == 0 ) {
			return cvars[i].get();
		}
	}
	return nullptr;
}

/*
============
idCVarSystemLocal::Add
============
*/
idInternalCVar *idCVarSystemLocal::Add( std::unique_ptr<idInternalCVar> cvar ) {
	const int hash = cvarHash.GenerateKey( cvar->nameString, false );
	cvarHash.Add( hash, cvars.size() );

	cvars.push_back( std::move( cvar ) );
	return cvars.back().get();
}

/*
============
idCVarSystemLocal::SetInternal
============
*/
void idCVarSystemLocal::SetInternal(
	const char *name, const char *value, int flags ) {
	if ( idInternalCVar *internal = FindInternal( name ) ) {
		internal->InternalSetString( value );
		internal->flags |= flags & ~CVAR_STATIC;
		internal->UpdateCheat();
	} else {
		Add( std::make_unique<idInternalCVar>( name, value, flags ) );
	}
}

/*
============
idCVarSystemLocal::idCVarSystemLocal
============
*/
idCVarSystemLocal::idCVarSystemLocal() {
	initialized = false;
	modifiedFlags = 0;
}

/*
============
idCVarSystemLocal::Init
============
*/
void idCVarSystemLocal::Init() {
	modifiedFlags = 0;

	cmdSystem->AddCommand(
		"toggle", Toggle_f, CMD_FL_SYSTEM, "toggles a cvar" );
	cmdSystem->AddCommand( "set", Set_f, CMD_FL_SYSTEM, "sets a cvar" );
	cmdSystem->AddCommand( "sets", SetS_f, CMD_FL_SYSTEM,
		"sets a cvar and flags it as server info" );
	cmdSystem->AddCommand( "setu", SetU_f, CMD_FL_SYSTEM,
		"sets a cvar and flags it as user info" );
	cmdSystem->AddCommand(
		"sett", SetT_f, CMD_FL_SYSTEM, "sets a cvar and flags it as tool" );
	cmdSystem->AddCommand(
		"seta", SetA_f, CMD_FL_SYSTEM, "sets a cvar and flags it as archive" );
	cmdSystem->AddCommand( "reset", Reset_f, CMD_FL_SYSTEM, "resets a cvar" );
	cmdSystem->AddCommand( "listCvars", List_f, CMD_FL_SYSTEM, "lists cvars" );
	cmdSystem->AddCommand(
		"cvar_restart", Restart_f, CMD_FL_SYSTEM, "restart the cvar system" );

	initialized = true;
}

/*
============
idCVarSystemLocal::Shutdown
============
*/
void idCVarSystemLocal::Shutdown() {
	cvars.clear();
	cvarHash.Free();
	moveCVarsToDict.Clear();
	initialized = false;
}

/*
============
idCVarSystemLocal::IsInitialized
============
*/
bool idCVarSystemLocal::IsInitialized() const {
	return initialized;
}

/*
============
idCVarSystemLocal::Register
============
*/
void idCVarSystemLocal::Register( idCVar *cvar ) {
	cvar->SetInternalVar( cvar );

	idInternalCVar *internal = FindInternal( cvar->GetName() );
	if ( internal ) {
		internal->Update( cvar );
	} else {
		internal = Add( std::make_unique<idInternalCVar>( cvar ) );
	}

	cvar->SetInternalVar( internal );
}

/*
============
idCVarSystemLocal::Find
============
*/
idCVar *idCVarSystemLocal::Find( const char *name ) {
	return FindInternal( name );
}

/*
============
idCVarSystemLocal::SetCVarString
============
*/
void idCVarSystemLocal::SetCVarString(
	const char *name, const char *value, int flags ) {
	SetInternal( name, value, flags );
}

/*
============
idCVarSystemLocal::SetCVarBool
============
*/
void idCVarSystemLocal::SetCVarBool(
	const char *name, const bool value, int flags ) {
	SetInternal( name, idStr( value ), flags );
}

/*
============
idCVarSystemLocal::SetCVarInteger
============
*/
void idCVarSystemLocal::SetCVarInteger(
	const char *name, const int value, int flags ) {
	SetInternal( name, idStr( value ), flags );
}

/*
============
idCVarSystemLocal::SetCVarFloat
============
*/
void idCVarSystemLocal::SetCVarFloat(
	const char *name, const float value, int flags ) {
	SetInternal( name, idStr( value ), flags );
}

/*
============
idCVarSystemLocal::GetCVarString
============
*/
const char *idCVarSystemLocal::GetCVarString( const char *name ) const {
	idInternalCVar *internal = FindInternal( name );
	if ( internal ) {
		return internal->GetString();
	}
	return "";
}

/*
============
idCVarSystemLocal::GetCVarBool
============
*/
bool idCVarSystemLocal::GetCVarBool( const char *name ) const {
	idInternalCVar *internal = FindInternal( name );
	if ( internal ) {
		return internal->GetBool();
	}
	return false;
}

/*
============
idCVarSystemLocal::GetCVarInteger
============
*/
int idCVarSystemLocal::GetCVarInteger( const char *name ) const {
	idInternalCVar *internal = FindInternal( name );
	if ( internal ) {
		return internal->GetInteger();
	}
	return 0;
}

/*
============
idCVarSystemLocal::GetCVarFloat
============
*/
float idCVarSystemLocal::GetCVarFloat( const char *name ) const {
	idInternalCVar *internal = FindInternal( name );
	if ( internal ) {
		return internal->GetFloat();
	}
	return 0.0f;
}

/*
============
idCVarSystemLocal::Command
============
*/
bool idCVarSystemLocal::Command( const idCmdArgs &args ) {
	idInternalCVar *internal;

	internal = FindInternal( args.Argv( 0 ) );

	if ( internal == nullptr ) {
		return false;
	}

	if ( args.Argc() == 1 ) {
		// print the variable
		common->Printf( "\"%s\" is:\"%s\"" S_COLOR_WHITE " default:\"%s\"\n",
			internal->nameString.c_str(), internal->valueString.c_str(),
			internal->resetString.c_str() );
		if ( idStr::Length( internal->GetDescription() ) > 0 ) {
			common->Printf( S_COLOR_WHITE "%s\n", internal->GetDescription() );
		}
	} else {
		// set the value
		internal->Set( args.Args(), false, false );
	}
	return true;
}

/*
============
idCVarSystemLocal::CommandCompletion
============
*/
void idCVarSystemLocal::CommandCompletion(
	void ( *callback )( const char *s ) ) {
	for ( const auto &cvar : cvars ) {
		callback( cvar->GetName() );
	}
}

/*
============
idCVarSystemLocal::ArgCompletion
============
*/
void idCVarSystemLocal::ArgCompletion(
	const char *cmdString, void ( *callback )( const char *s ) ) {
	idCmdArgs args;

	args.TokenizeString( cmdString, false );

	const idInternalCVar *cvar = FindInternal( args.Argv( 0 ) );
	if ( cvar && cvar->valueCompletion ) {
		cvar->valueCompletion( args, callback );
	}
}

/*
============
idCVarSystemLocal::SetModifiedFlags
============
*/
void idCVarSystemLocal::SetModifiedFlags( int flags ) {
	modifiedFlags |= flags;
}

/*
============
idCVarSystemLocal::GetModifiedFlags
============
*/
int idCVarSystemLocal::GetModifiedFlags() const {
	return modifiedFlags;
}

/*
============
idCVarSystemLocal::ClearModifiedFlags
============
*/
void idCVarSystemLocal::ClearModifiedFlags( int flags ) {
	modifiedFlags &= ~flags;
}

/*
============
idCVarSystemLocal::ResetFlaggedVariables
============
*/
void idCVarSystemLocal::ResetFlaggedVariables( int flags ) {
	for ( const auto &cvar : cvars ) {
		if ( cvar->GetFlags() & flags ) {
			cvar->Set( nullptr, true, true );
		}
	}
}

/*
============
idCVarSystemLocal::RemoveFlaggedAutoCompletion
============
*/
void idCVarSystemLocal::RemoveFlaggedAutoCompletion( int flags ) {
	for ( const auto &cvar : cvars ) {
		if ( cvar->GetFlags() & flags ) {
			cvar->valueCompletion = nullptr;
		}
	}
}

/*
============
idCVarSystemLocal::WriteFlaggedVariables

Appends lines containing "set variable value" for all variables
with the "flags" flag set to true.
============
*/
void idCVarSystemLocal::WriteFlaggedVariables(
	int flags, const char *setCmd, idFile *f ) const {
	for ( const auto &cvar : cvars ) {
		if ( cvar->GetFlags() & flags ) {
			f->Printf(
				"%s %s \"%s\"\n", setCmd, cvar->GetName(), cvar->GetString() );
		}
	}
}

/*
============
idCVarSystemLocal::MoveCVarsToDict
============
*/
const idDict *idCVarSystemLocal::MoveCVarsToDict( int flags ) const {
	moveCVarsToDict.Clear();
	for ( const auto &cvar : cvars ) {
		if ( cvar->GetFlags() & flags ) {
			moveCVarsToDict.Set( cvar->GetName(), cvar->GetString() );
		}
	}
	return &moveCVarsToDict;
}

/*
============
idCVarSystemLocal::SetCVarsFromDict
============
*/
void idCVarSystemLocal::SetCVarsFromDict( const idDict &dict ) {
	idInternalCVar *internal;

	for ( int i = 0; i < dict.GetNumKeyVals(); i++ ) {
		const idKeyValue *kv = dict.GetKeyVal( i );
		internal = FindInternal( kv->GetKey() );
		if ( internal ) {
			internal->InternalServerSetString( kv->GetValue() );
		}
	}
}

/*
============
idCVarSystemLocal::Toggle_f
============
*/
void idCVarSystemLocal::Toggle_f( const idCmdArgs &args ) {
	int         argc, i;
	float       current, set;
	const char *text;

	argc = args.Argc();
	if ( argc < 2 ) {
		common->Printf(
			"usage:\n"
			"   toggle <variable>  - toggles between 0 and 1\n"
			"   toggle <variable> <value> - toggles between 0 and <value>\n"
			"   toggle <variable> [string 1] [string 2]...[string n] - cycles "
			"through all strings\n" );
		return;
	}

	idInternalCVar *cvar = localCVarSystem.FindInternal( args.Argv( 1 ) );

	if ( cvar == nullptr ) {
		common->Warning( "Toggle_f: cvar \"%s\" not found", args.Argv( 1 ) );
		return;
	}

	if ( argc > 3 ) {
		// cycle through multiple values
		text = cvar->GetString();
		for ( i = 2; i < argc; i++ ) {
			if ( !idStr::Icmp( text, args.Argv( i ) ) ) {
				// point to next value
				i++;
				break;
			}
		}
		if ( i >= argc ) {
			i = 2;
		}

		common->Printf( "set %s = %s\n", args.Argv( 1 ), args.Argv( i ) );
		cvar->Set( va( "%s", args.Argv( i ) ), false, false );
	} else {
		// toggle between 0 and 1
		current = cvar->GetFloat();
		if ( argc == 3 ) {
			set = atof( args.Argv( 2 ) );
		} else {
			set = 1.0f;
		}
		if ( current == 0.0f ) {
			current = set;
		} else {
			current = 0.0f;
		}
		common->Printf( "set %s = %f\n", args.Argv( 1 ), current );
		cvar->Set( idStr( current ), false, false );
	}
}

/*
============
idCVarSystemLocal::Set_f
============
*/
void idCVarSystemLocal::Set_f( const idCmdArgs &args ) {
	if ( args.Argc() < 2 ) {
		common->Printf( "usage: %s <variable> <value>\n", args.Argv( 0 ) );
		return;
	}

	localCVarSystem.SetCVarString( args.Argv( 1 ), args.Args( 2, -1 ) );
}

/*
============
idCVarSystemLocal::SetWithFlags
============
*/
void idCVarSystemLocal::SetWithFlags( const idCmdArgs &args, int flags ) {
	Set_f( args );

	if ( idInternalCVar *cvar =
			 localCVarSystem.FindInternal( args.Argv( 1 ) ) ) {
		cvar->flags |= flags;
	}
}

/*
============
idCVarSystemLocal::SetS_f
============
*/
void idCVarSystemLocal::SetS_f( const idCmdArgs &args ) {
	SetWithFlags( args, CVAR_SERVERINFO | CVAR_ARCHIVE );
}

/*
============
idCVarSystemLocal::SetU_f
============
*/
void idCVarSystemLocal::SetU_f( const idCmdArgs &args ) {
	SetWithFlags( args, CVAR_USERINFO | CVAR_ARCHIVE );
}

/*
============
idCVarSystemLocal::SetT_f
============
*/
void idCVarSystemLocal::SetT_f( const idCmdArgs &args ) {
	SetWithFlags( args, CVAR_TOOL );
}

/*
============
idCVarSystemLocal::SetA_f

Config files set every archived variable with this. Doesn't archive a variable
the code doesn't know, or the config would keep the ones that are gone forever.
============
*/
void idCVarSystemLocal::SetA_f( const idCmdArgs &args ) {
	Set_f( args );
}

/*
============
idCVarSystemLocal::Reset_f
============
*/
void idCVarSystemLocal::Reset_f( const idCmdArgs &args ) {
	idInternalCVar *cvar;

	if ( args.Argc() != 2 ) {
		common->Printf( "usage: reset <variable>\n" );
		return;
	}
	cvar = localCVarSystem.FindInternal( args.Argv( 1 ) );
	if ( !cvar ) {
		return;
	}

	cvar->Set( nullptr, false, false );
}

/*
============
DescribeType
============
*/
static idStr DescribeType( const idCVar &cvar ) {
	const int  flags = cvar.GetFlags();
	const bool hasRange = cvar.GetMinValue() < cvar.GetMaxValue();

	if ( flags & CVAR_BOOL ) {
		return S_COLOR_CYAN "bool";
	}

	if ( flags & CVAR_INTEGER ) {
		return hasRange ? va( S_COLOR_GREEN "int " S_COLOR_WHITE "[%d, %d]",
							  FloatToInteger( cvar.GetMinValue() ),
							  FloatToInteger( cvar.GetMaxValue() ) )
						: S_COLOR_GREEN "int";
	}

	if ( flags & CVAR_FLOAT ) {
		return hasRange ? va( S_COLOR_RED "float " S_COLOR_WHITE "[%s, %s]",
							  idStr( cvar.GetMinValue() ).c_str(),
							  idStr( cvar.GetMaxValue() ).c_str() )
						: S_COLOR_RED "float";
	}

	idStr       type = S_COLOR_WHITE "string";
	const char *separator = " [";

	if ( const char **values = cvar.GetValueStrings() ) {
		for ( ; *values; values++ ) {
			type += separator;
			type += *values;
			separator = ", ";
		}
		type += "]";
	}
	return type;
}

/*
============
DescribeFlags
============
*/
static idStr DescribeFlags( int flags ) {
	struct flagName_t {
		int         flag;
		const char *name;
	};

	static constexpr flagName_t types[] = {
		{ CVAR_BOOL, S_COLOR_CYAN "B " },
		{ CVAR_INTEGER, S_COLOR_GREEN "I " },
		{ CVAR_FLOAT, S_COLOR_RED "F " },
		{ CVAR_ALL, S_COLOR_WHITE "S " },
	};
	static constexpr flagName_t systems[] = {
		{ CVAR_SYSTEM, S_COLOR_WHITE "SYS  " },
		{ CVAR_RENDERER, S_COLOR_WHITE "RNDR " },
		{ CVAR_SOUND, S_COLOR_WHITE "SND  " },
		{ CVAR_GUI, S_COLOR_WHITE "GUI  " },
		{ CVAR_GAME, S_COLOR_WHITE "GAME " },
		{ CVAR_TOOL, S_COLOR_WHITE "TOOL " },
		{ CVAR_ALL, S_COLOR_WHITE "     " },
	};
	static constexpr flagName_t properties[] = {
		{ CVAR_USERINFO, "UI " },
		{ CVAR_SERVERINFO, "SI " },
		{ CVAR_STATIC, "ST " },
		{ CVAR_CHEAT, "CH " },
		{ CVAR_INIT, "IN " },
		{ CVAR_ROM, "RO " },
		{ CVAR_ARCHIVE, "AR " },
		{ CVAR_MODIFIED, "MO " },
	};

	const auto isSet = [flags]( const flagName_t &f ) {
		return f.flag == CVAR_ALL || ( flags & f.flag );
	};

	idStr names;
	names += std::ranges::find_if( types, isSet )->name;
	names += std::ranges::find_if( systems, isSet )->name;
	for ( const flagName_t &property : properties ) {
		names += isSet( property ) ? property.name : "   ";
	}
	return names;
}

/*
============
idCVarSystemLocal::ListByFlags
============
*/
void idCVarSystemLocal::ListByFlags(
	const idCmdArgs &args, cvarFlags_t flags ) {
	enum {
		SHOW_VALUE,
		SHOW_DESCRIPTION,
		SHOW_TYPE,
		SHOW_FLAGS
	} show = SHOW_VALUE;

	// a minus is a token of its own
	const idStr dash = args.Argv( 1 );
	if ( dash == "-" || dash == "/" ) {
		const idStr option = args.Argv( 2 );

		if ( option.Icmp( "help" ) == 0 || option == "?" ) {
			show = SHOW_DESCRIPTION;
		} else if ( option.Icmp( "type" ) == 0
			|| option.Icmp( "range" ) == 0 ) {
			show = SHOW_TYPE;
		} else if ( option.Icmp( "flags" ) == 0 ) {
			show = SHOW_FLAGS;
		}
	}

	idStr match = args.Args( show == SHOW_VALUE ? 1 : 3, -1 );
	match.Replace( " ", "" );

	std::vector<const idInternalCVar *> matches;
	for ( const auto &cvar : localCVarSystem.cvars ) {
		if ( !( cvar->GetFlags() & flags ) ) {
			continue;
		}
		if ( match.IsEmpty() || cvar->nameString.Filter( match, false ) ) {
			matches.push_back( cvar.get() );
		}
	}

	std::ranges::sort(
		matches, []( const idInternalCVar *a, const idInternalCVar *b ) {
			return a->nameString.Icmp( b->nameString ) < 0;
		} );

	idStr indent;
	indent.Fill( ' ', NUM_NAME_CHARS );
	indent.Insert( "\n", 0 );

	for ( const idInternalCVar *cvar : matches ) {
		idStr text;
		switch ( show ) {
			case SHOW_VALUE:
				text = va( S_COLOR_WHITE "\"%s\"", cvar->GetString() );
				break;
			case SHOW_DESCRIPTION:
				text = S_COLOR_WHITE
					+ WrapText(
						cvar->GetDescription(), NUM_DESCRIPTION_CHARS, indent );
				break;
			case SHOW_TYPE: text = DescribeType( *cvar ); break;
			case SHOW_FLAGS: text = DescribeFlags( cvar->GetFlags() ); break;
		}
		common->Printf( FORMAT_STRING "%s\n", cvar->GetName(), text.c_str() );
	}

	common->Printf( "\n%zu cvars listed\n\n", matches.size() );
	common->Printf(
		"listCvar [search string]          = list cvar values\n"
		"listCvar -help [search string]    = list cvar descriptions\n"
		"listCvar -type [search string]    = list cvar types\n"
		"listCvar -flags [search string]   = list cvar flags\n" );
}

/*
============
idCVarSystemLocal::List_f
============
*/
void idCVarSystemLocal::List_f( const idCmdArgs &args ) {
	ListByFlags( args, CVAR_ALL );
}

/*
============
idCVarSystemLocal::Restart_f
============
*/
void idCVarSystemLocal::Restart_f( const idCmdArgs &args ) {
	std::vector<std::unique_ptr<idInternalCVar>> old;
	old.swap( localCVarSystem.cvars );
	localCVarSystem.cvarHash.Clear();

	for ( auto &cvar : old ) {
		// don't mess with rom values
		if ( cvar->flags & ( CVAR_ROM | CVAR_INIT ) ) {
			localCVarSystem.Add( std::move( cvar ) );
			continue;
		}

		// throw out any variables the user created
		if ( !( cvar->flags & CVAR_STATIC ) ) {
			continue;
		}

		localCVarSystem.Add( std::move( cvar ) )->Set( nullptr, true, true );
	}
}
