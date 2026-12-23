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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3
/*
sys_event.h

Event are used for scheduling tasks and for linking script commands.
*/
#pragma once

#include <span>

#define D_EVENT_MAXARGS 8

#define D_EVENT_VOID        ( (char)0 )
#define D_EVENT_INTEGER     'd'
#define D_EVENT_FLOAT       'f'
#define D_EVENT_VECTOR      'v'
#define D_EVENT_STRING      's'
#define D_EVENT_ENTITY      'e'
#define D_EVENT_ENTITY_NULL 'E' // event can handle NULL entity pointers
#define D_EVENT_TRACE       't'

#define MAX_EVENTS 4096

// a string on the script stack or in an event, with the zero at its end
constexpr int MAX_STRING_LEN = 128;

// a vector on the script stack or in an event, aligned to a pointer
constexpr int E_EVENT_SIZEOF_VEC =
	( sizeof( idVec3 ) + sizeof( intptr_t ) - 1 ) & ~( sizeof( intptr_t ) - 1 );

class idClass;
class idTypeInfo;
class idEventArg;

/*
================
idEventArgSize

What an argument takes in a scheduled event, 0 for an unknown type. Saved
games hold the sum, so it can't change.
================
*/
constexpr size_t idEventArgSize( char type ) {
	switch ( type ) {
		case D_EVENT_INTEGER:
		case D_EVENT_FLOAT:
		case D_EVENT_ENTITY:
		case D_EVENT_ENTITY_NULL: return sizeof( intptr_t );

		case D_EVENT_VECTOR: return E_EVENT_SIZEOF_VEC;

		case D_EVENT_STRING: return MAX_STRING_LEN;

		// if there is one, the trace, the name of its material
		case D_EVENT_TRACE:
			return sizeof( bool ) + sizeof( trace_t ) + MAX_STRING_LEN;

		default: return 0;
	}
}

/*
================
ReadValue

A value from the data of an event or a script. What is in there is known
only at run time, and it is not always aligned
================
*/
template<class type>
type ReadValue( const byte *data ) {
	type value;

	memcpy( &value, data, sizeof( value ) );
	return value;
}

/*
================
WriteValue
================
*/
template<class type>
void WriteValue( byte *data, const type &value ) {
	memcpy( data, &value, sizeof( value ) );
}

/***********************************************************************

  idEventFormat, idEventReturn

  The types in the declaration of an event. A wrong one does not compile.

***********************************************************************/

class idEventFormat {
public:
	consteval idEventFormat( const char *format )
		: format( format ? format : "" ) {
		int numArgs = 0;

		for ( const char *type = this->format; *type; type++ ) {
			if ( !idEventArgSize( *type ) ) {
				throw "events can't carry this type";
			}
			if ( ++numArgs > D_EVENT_MAXARGS ) {
				throw "too many arguments for an event";
			}
		}
	}

	constexpr const char *c_str() const { return format; }

private:
	const char *format;
};

class idEventReturn {
public:
	consteval idEventReturn( char type ) : type( type ) {
		if ( type != D_EVENT_VOID && !idEventArgSize( type ) ) {
			throw "events can't return this type";
		}
		if ( type == D_EVENT_TRACE ) {
			throw "scripts have no type for a trace";
		}
	}

	constexpr operator char() const { return type; }

private:
	char type;
};

/***********************************************************************

  idEventDef

  The declaration of an event: its name in scripts and what it takes and
  returns. All of them are global objects, which register themselves.

***********************************************************************/

class idEventDef {
private:
	const char *name;
	const char *formatspec;
	char        returnType;
	int         numargs;
	size_t      argsize;
	int         argOffset[D_EVENT_MAXARGS];
	int         eventnum;

	static idEventDef *eventDefList[MAX_EVENTS];
	static int         numEventDefs;

public:
	idEventDef( const char *command, idEventFormat formatspec = nullptr,
		idEventReturn returnType = D_EVENT_VOID );

	const char *GetName() const;
	const char *GetArgFormat() const;
	bool TakesArgs( const char *argTypes ) const;
	char GetReturnType() const;
	int GetEventNum() const;
	int GetNumArgs() const;
	size_t GetArgSize() const;
	int GetArgOffset( int arg ) const;

	static int NumEventCommands();
	static const idEventDef *GetEventCommand( int eventnum );
	static const idEventDef *FindEvent( const char *name );
};

class idSaveGame;
class idRestoreGame;

/***********************************************************************

  idEvent

  An event that waits for its time, with a copy of its arguments.

***********************************************************************/

class idEvent {
private:
	const idEventDef *eventdef;
	byte             *data;
	int               time;
	idClass          *object;
	const idTypeInfo *typeinfo;

	idLinkList<idEvent> eventNode;

	static idDynamicBlockAlloc<byte, 16 * 1024, 256> eventDataAllocator;

	static void CheckArgs(
		const idEventDef *evdef, std::span<const idEventArg> args );

	void AllocData();
	void ServiceArgs(
		intptr_t args[D_EVENT_MAXARGS], trace_t traces[D_EVENT_MAXARGS] ) const;

	static void ServiceQueue( idLinkList<idEvent> &queue, const int &time );

	void SaveHeader( idSaveGame *savefile ) const;
	void SaveArgs( idSaveGame *savefile ) const;
	static idEvent *RestoreHeader(
		idRestoreGame *savefile, idLinkList<idEvent> &queue );
	void RestoreArgs( idRestoreGame *savefile );

	static void SaveTrace( idSaveGame *savefile, const byte *data );
	static void RestoreTrace( idRestoreGame *savefile, byte *data );

public:
	static bool initialized;

	~idEvent();

	static idEvent *Alloc(
		const idEventDef *evdef, std::span<const idEventArg> args );
	static void CopyArgs( const idEventDef *evdef,
		std::span<const idEventArg> args, intptr_t data[D_EVENT_MAXARGS] );

	void Free();
	void Schedule( idClass *object, const idTypeInfo *cls, int time );

	static void CancelEvents(
		const idClass *obj, const idEventDef *evdef = nullptr );
	static void ClearEventList();
	static void ServiceEvents();
#ifdef _D3XP
	static void ServiceFastEvents();
#endif
	static void Init();
	static void Shutdown();

	// save games
	// archives object for save game file
	static void Save( idSaveGame *savefile );

	// unarchives object from save game file
	static void Restore( idRestoreGame *savefile );
};

/*
================
idEventDef::GetName
================
*/
ID_INLINE const char *idEventDef::GetName() const {
	return name;
}

/*
================
idEventDef::GetArgFormat
================
*/
ID_INLINE const char *idEventDef::GetArgFormat() const {
	return formatspec;
}

/*
================
idEventDef::GetReturnType
================
*/
ID_INLINE char idEventDef::GetReturnType() const {
	return returnType;
}

/*
================
idEventDef::GetNumArgs
================
*/
ID_INLINE int idEventDef::GetNumArgs() const {
	return numargs;
}

/*
================
idEventDef::GetArgSize
================
*/
ID_INLINE size_t idEventDef::GetArgSize() const {
	return argsize;
}

/*
================
idEventDef::GetArgOffset
================
*/
ID_INLINE int idEventDef::GetArgOffset( int arg ) const {
	assert( ( arg >= 0 ) && ( arg < D_EVENT_MAXARGS ) );
	return argOffset[arg];
}

/*
================
idEventDef::GetEventNum
================
*/
ID_INLINE int idEventDef::GetEventNum() const {
	return eventnum;
}
