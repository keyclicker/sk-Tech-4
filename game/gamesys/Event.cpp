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
sys_event.cpp

Event are used for scheduling tasks and for linking script commands.

*/

#include "../../idlib/precompiled.h"

#include "../Game_local.h"

#define MAX_EVENTSPERFRAME 4096

/***********************************************************************

  idEventDef

***********************************************************************/

idEventDef *idEventDef::eventDefList[MAX_EVENTS];
int         idEventDef::numEventDefs = 0;

static bool eventError = false;
static char eventErrorMsg[128];

/*
================
idEventDef::idEventDef
================
*/
idEventDef::idEventDef(
	const char *command, idEventFormat format, idEventReturn returnType )
	: name( command ),
	  formatspec( format.c_str() ),
	  returnType( returnType ),
	  numargs( strlen( formatspec ) ),
	  argsize( 0 ),
	  argOffset{} {
	assert( command );
	assert( !idEvent::initialized );

	for ( int i = 0; i < numargs; i++ ) {
		argOffset[i] = argsize;
		argsize += idEventArgSize( formatspec[i] );
	}

	// go through the list of defined events and check for duplicates
	// and mismatched format strings
	eventnum = numEventDefs;
	for ( int i = 0; i < numEventDefs; i++ ) {
		const idEventDef *ev = eventDefList[i];
		if ( strcmp( name, ev->name ) != 0 ) {
			continue;
		}

		if ( strcmp( formatspec, ev->formatspec ) != 0 ) {
			eventError = true;
			idStr::snPrintf( eventErrorMsg, sizeof( eventErrorMsg ),
				"idEvent '%s' defined twice with same name but differing "
				"format strings ('%s'!='%s').",
				name, formatspec, ev->formatspec );
			return;
		}

		if ( ev->returnType != this->returnType ) {
			eventError = true;
			idStr::snPrintf( eventErrorMsg, sizeof( eventErrorMsg ),
				"idEvent '%s' defined twice with same name but differing "
				"return types ('%c'!='%c').",
				name, this->returnType, ev->returnType );
			return;
		}

		// Don't bother putting the duplicate event in list.
		eventnum = ev->eventnum;
		return;
	}

	if ( numEventDefs >= MAX_EVENTS ) {
		eventError = true;
		idStr::snPrintf( eventErrorMsg, sizeof( eventErrorMsg ),
			"numEventDefs >= MAX_EVENTS" );
		return;
	}

	eventDefList[numEventDefs] = this;
	numEventDefs++;
}

/*
================
idEventDef::NumEventCommands
================
*/
int idEventDef::NumEventCommands() {
	return numEventDefs;
}

/*
================
idEventDef::GetEventCommand
================
*/
const idEventDef *idEventDef::GetEventCommand( int eventnum ) {
	return eventDefList[eventnum];
}

/*
================
idEventDef::FindEvent
================
*/
const idEventDef *idEventDef::FindEvent( const char *name ) {
	idEventDef *ev;
	int         num;
	int         i;

	assert( name );

	num = numEventDefs;
	for ( i = 0; i < num; i++ ) {
		ev = eventDefList[i];
		if ( strcmp( name, ev->name ) == 0 ) {
			return ev;
		}
	}

	return nullptr;
}

/*
================
idEventDef::TakesArgs

true if a handler with these arguments can take the ones of the event
================
*/
bool idEventDef::TakesArgs( const char *argTypes ) const {
	if ( strlen( argTypes ) != (size_t)numargs ) {
		return false;
	}

	for ( int i = 0; i < numargs; i++ ) {
		char type = formatspec[i] == D_EVENT_ENTITY_NULL ? D_EVENT_ENTITY
														 : formatspec[i];

		if ( argTypes[i] != type ) {
			return false;
		}
	}
	return true;
}

/***********************************************************************

  idEvent

***********************************************************************/

static idLinkList<idEvent> FreeEvents;
static idLinkList<idEvent> EventQueue;
#ifdef _D3XP
static idLinkList<idEvent> FastEventQueue;
#endif
static idEvent EventPool[MAX_EVENTS];

bool idEvent::initialized = false;

idDynamicBlockAlloc<byte, 16 * 1024, 256> idEvent::eventDataAllocator;

/*
================
idEvent::~idEvent()
================
*/
idEvent::~idEvent() {
	Free();
}

/*
================
ReadValue

a value from the data of an event, where nothing is aligned
================
*/
template<class type>
static type ReadValue( const byte *data ) {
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
static void WriteValue( byte *data, const type &value ) {
	memcpy( data, &value, sizeof( value ) );
}

// where the parts of a trace are in the data of an event: is there one, the
// trace, the name of its material
static constexpr int TRACE_OFFSET = sizeof( bool );
static constexpr int TRACE_MATERIAL_OFFSET = TRACE_OFFSET + sizeof( trace_t );

/*
================
idEvent::CheckArgs

An error if the event does not take these arguments
================
*/
void idEvent::CheckArgs(
	const idEventDef *evdef, std::span<const idEventArg> args ) {
	const char *format = evdef->GetArgFormat();

	if ( args.size() != (size_t)evdef->GetNumArgs() ) {
		gameLocal.Error( "idEvent::CheckArgs : Wrong number of args for '%s' "
						 "event.",
			evdef->GetName() );
	}

	for ( size_t i = 0; i < args.size(); i++ ) {
		if ( format[i] == args[i].type ) {
			continue;
		}

		// when NULL is passed in for an entity, it gets cast as an integer 0,
		// so don't give an error when it happens
		if ( ( format[i] == D_EVENT_TRACE || format[i] == D_EVENT_ENTITY )
			&& args[i].type == D_EVENT_INTEGER && args[i].value == 0 ) {
			continue;
		}

		gameLocal.Error( "idEvent::CheckArgs : Wrong type passed in for arg "
						 "# %d on '%s' event.",
			(int)i, evdef->GetName() );
	}
}

/*
================
idEvent::AllocData
================
*/
void idEvent::AllocData() {
	const int size = eventdef->GetArgSize();

	if ( !size ) {
		data = nullptr;
		return;
	}

	data = eventDataAllocator.Alloc( size );
	memset( data, 0, size );
}

/*
================
idEvent::Alloc
================
*/
idEvent *idEvent::Alloc(
	const idEventDef *evdef, std::span<const idEventArg> args ) {
	CheckArgs( evdef, args );

	if ( FreeEvents.IsListEmpty() ) {
		gameLocal.Error( "idEvent::Alloc : No more free events" );
	}

	idEvent *ev = FreeEvents.Next();
	ev->eventNode.Remove();

	ev->eventdef = evdef;
	ev->AllocData();

	const char *format = evdef->GetArgFormat();
	for ( size_t i = 0; i < args.size(); i++ ) {
		const intptr_t value = args[i].value;
		byte          *dataPtr = &ev->data[evdef->GetArgOffset( i )];

		switch ( format[i] ) {
			case D_EVENT_FLOAT:
			case D_EVENT_INTEGER:
				WriteValue( dataPtr, static_cast<int>( value ) );
				break;

			case D_EVENT_VECTOR:
				if ( value ) {
					WriteValue(
						dataPtr, *reinterpret_cast<const idVec3 *>( value ) );
				}
				break;

			case D_EVENT_STRING:
				if ( value ) {
					idStr::Copynz( reinterpret_cast<char *>( dataPtr ),
						reinterpret_cast<const char *>( value ),
						MAX_STRING_LEN );
				}
				break;

			case D_EVENT_ENTITY:
			case D_EVENT_ENTITY_NULL: {
				idEntityPtr<idEntity> entity;

				entity = reinterpret_cast<idEntity *>( value );
				WriteValue( dataPtr, entity );
				break;
			}

			case D_EVENT_TRACE:
				if ( value ) {
					const auto &trace =
						*reinterpret_cast<const trace_t *>( value );

					WriteValue( dataPtr, true );
					WriteValue( dataPtr + TRACE_OFFSET, trace );

					// save off the material as a string since the pointer won't
					// be valid in save games. since we save off the entire
					// trace_t structure, if the material is NULL here, it will
					// be NULL when we process it, so we don't need to save off
					// anything in that case.
					if ( trace.c.material ) {
						idStr::Copynz( reinterpret_cast<char *>(
										   dataPtr + TRACE_MATERIAL_OFFSET ),
							trace.c.material->GetName(), MAX_STRING_LEN );
					}
				}
				break;
		}
	}

	return ev;
}

/*
================
idEvent::CopyArgs
================
*/
void idEvent::CopyArgs( const idEventDef *evdef,
	std::span<const idEventArg> args, intptr_t data[D_EVENT_MAXARGS] ) {
	CheckArgs( evdef, args );

	for ( size_t i = 0; i < args.size(); i++ ) {
		data[i] = args[i].value;
	}
}

/*
================
idEvent::Free
================
*/
void idEvent::Free() {
	if ( data ) {
		eventDataAllocator.Free( data );
		data = nullptr;
	}

	eventdef = nullptr;
	time = 0;
	object = nullptr;
	typeinfo = nullptr;

	eventNode.SetOwner( this );
	eventNode.AddToEnd( FreeEvents );
}

/*
================
idEvent::Schedule
================
*/
void idEvent::Schedule( idClass *obj, const idTypeInfo *type, int time ) {
	idEvent *event;

	assert( initialized );
	if ( !initialized ) {
		return;
	}

	object = obj;
	typeinfo = type;

	// wraps after 24 days...like I care. ;)
	this->time = gameLocal.time + time;

	eventNode.Remove();

#ifdef _D3XP
	if ( obj->IsType( idEntity::Type )
		&& ( ( (idEntity *)( obj ) )->timeGroup == TIME_GROUP2 ) ) {
		event = FastEventQueue.Next();
		while ( ( event != nullptr ) && ( this->time >= event->time ) ) {
			event = event->eventNode.Next();
		}

		if ( event ) {
			eventNode.InsertBefore( event->eventNode );
		} else {
			eventNode.AddToEnd( FastEventQueue );
		}

		return;
	} else {
		this->time = gameLocal.slow.time + time;
	}
#endif

	event = EventQueue.Next();
	while ( ( event != nullptr ) && ( this->time >= event->time ) ) {
		event = event->eventNode.Next();
	}

	if ( event ) {
		eventNode.InsertBefore( event->eventNode );
	} else {
		eventNode.AddToEnd( EventQueue );
	}
}

/*
================
idEvent::CancelEvents
================
*/
void idEvent::CancelEvents( const idClass *obj, const idEventDef *evdef ) {
	idEvent *event;
	idEvent *next;

	if ( !initialized ) {
		return;
	}

	for ( event = EventQueue.Next(); event != nullptr; event = next ) {
		next = event->eventNode.Next();
		if ( event->object == obj ) {
			if ( !evdef || ( evdef == event->eventdef ) ) {
				event->Free();
			}
		}
	}

#ifdef _D3XP
	for ( event = FastEventQueue.Next(); event != nullptr; event = next ) {
		next = event->eventNode.Next();
		if ( event->object == obj ) {
			if ( !evdef || ( evdef == event->eventdef ) ) {
				event->Free();
			}
		}
	}
#endif
}

/*
================
idEvent::ClearEventList
================
*/
void idEvent::ClearEventList() {
	int i;

	//
	// initialize lists
	//
	FreeEvents.Clear();
	EventQueue.Clear();

	//
	// add the events to the free list
	//
	for ( i = 0; i < MAX_EVENTS; i++ ) {
		EventPool[i].Free();
	}
}

/*
================
idEvent::ServiceArgs

The arguments as a handler takes them. Those that are passed as pointers stay
in the data of the event, only a trace is not aligned there.
================
*/
void idEvent::ServiceArgs(
	intptr_t args[D_EVENT_MAXARGS], trace_t traces[D_EVENT_MAXARGS] ) const {
	const char *format = eventdef->GetArgFormat();

	for ( int i = 0; i < eventdef->GetNumArgs(); i++ ) {
		const byte *dataPtr = &data[eventdef->GetArgOffset( i )];

		switch ( format[i] ) {
			case D_EVENT_FLOAT:
			case D_EVENT_INTEGER: args[i] = ReadValue<int>( dataPtr ); break;

			case D_EVENT_VECTOR:
			case D_EVENT_STRING:
				args[i] = reinterpret_cast<intptr_t>( dataPtr );
				break;

			case D_EVENT_ENTITY:
			case D_EVENT_ENTITY_NULL:
				args[i] = reinterpret_cast<intptr_t>(
					ReadValue<idEntityPtr<idEntity>>( dataPtr ).GetEntity() );
				break;

			case D_EVENT_TRACE:
				if ( !ReadValue<bool>( dataPtr ) ) {
					args[i] = 0;
					break;
				}

				traces[i] = ReadValue<trace_t>( dataPtr + TRACE_OFFSET );
				if ( traces[i].c.material ) {
					// look up the material name to get the material pointer
					traces[i].c.material = declManager->FindMaterial(
						reinterpret_cast<const char *>(
							dataPtr + TRACE_MATERIAL_OFFSET ) );
				}
				args[i] = reinterpret_cast<intptr_t>( &traces[i] );
				break;
		}
	}
}

/*
================
idEvent::ServiceQueue

Handle the events up to a time, which a handler may change
================
*/
void idEvent::ServiceQueue( idLinkList<idEvent> &queue, const int &time ) {
	int num = 0;

	while ( !queue.IsListEmpty() ) {
		idEvent *event = queue.Next();
		assert( event );

		if ( event->time > time ) {
			break;
		}

		intptr_t args[D_EVENT_MAXARGS];
		trace_t  traces[D_EVENT_MAXARGS];
		event->ServiceArgs( args, traces );

		// the event is removed from its list so that if then object
		// is deleted, the event won't be freed twice
		event->eventNode.Remove();
		assert( event->object );
		event->object->ProcessEventArgPtr( event->eventdef, args );

		// return the event to the free list
		event->Free();

		// Don't allow ourselves to stay in here too long.  An abnormally high
		// number of events being processed is evidence of an infinite loop of
		// events.
		num++;
		if ( num > MAX_EVENTSPERFRAME ) {
			gameLocal.Error(
				"Event overflow.  Possible infinite loop in script." );
		}
	}
}

/*
================
idEvent::ServiceEvents
================
*/
void idEvent::ServiceEvents() {
	ServiceQueue( EventQueue, gameLocal.time );
}

#ifdef _D3XP
/*
================
idEvent::ServiceFastEvents
================
*/
void idEvent::ServiceFastEvents() {
	ServiceQueue( FastEventQueue, gameLocal.fast.time );
}
#endif

/*
================
idEvent::Init
================
*/
void idEvent::Init() {
	gameLocal.Printf( "Initializing event system\n" );

	if ( eventError ) {
		gameLocal.Error( "%s", eventErrorMsg );
	}

	if ( initialized ) {
		gameLocal.Printf( "...already initialized\n" );
		ClearEventList();
		return;
	}

	ClearEventList();

	eventDataAllocator.Init();

	gameLocal.Printf(
		"...%i event definitions\n", idEventDef::NumEventCommands() );

	// the event system has started
	initialized = true;
}

/*
================
idEvent::Shutdown
================
*/
void idEvent::Shutdown() {
	gameLocal.Printf( "Shutdown event system\n" );

	if ( !initialized ) {
		gameLocal.Printf( "...not started\n" );
		return;
	}

	ClearEventList();

	eventDataAllocator.Shutdown();

	// say it is now shutdown
	initialized = false;
}

/*
================
idEvent::SaveHeader

What there is to every event, before its arguments
================
*/
void idEvent::SaveHeader( idSaveGame *savefile ) const {
	savefile->WriteInt( time );
	savefile->WriteString( eventdef->GetName() );
	savefile->WriteString( typeinfo->classname );
	savefile->WriteObject( object );
	savefile->WriteInt( eventdef->GetArgSize() );
}

/*
================
idEvent::SaveArgs
================
*/
void idEvent::SaveArgs( idSaveGame *savefile ) const {
	const char *format = eventdef->GetArgFormat();

	for ( int i = 0; i < eventdef->GetNumArgs(); i++ ) {
		const byte *dataPtr = &data[eventdef->GetArgOffset( i )];

		switch ( format[i] ) {
			case D_EVENT_FLOAT:
				savefile->WriteFloat( ReadValue<float>( dataPtr ) );
				break;

			case D_EVENT_INTEGER:
				savefile->WriteInt( ReadValue<int>( dataPtr ) );
				break;

			case D_EVENT_ENTITY:
			case D_EVENT_ENTITY_NULL:
				ReadValue<idEntityPtr<idEntity>>( dataPtr ).Save( savefile );
				break;

			case D_EVENT_VECTOR:
				savefile->WriteVec3( ReadValue<idVec3>( dataPtr ) );
				break;

			case D_EVENT_STRING:
				savefile->WriteString(
					reinterpret_cast<const char *>( dataPtr ) );
				break;

			case D_EVENT_TRACE: SaveTrace( savefile, dataPtr ); break;
		}
	}
}

/*
================
idEvent::Save
================
*/
void idEvent::Save( idSaveGame *savefile ) {
	savefile->WriteInt( EventQueue.Num() );

	for ( const idEvent *event = EventQueue.Next(); event != nullptr;
		event = event->eventNode.Next() ) {
		event->SaveHeader( savefile );
		event->SaveArgs( savefile );
	}

#ifdef _D3XP
	// Save the Fast EventQueue, the arguments as they are in memory
	savefile->WriteInt( FastEventQueue.Num() );

	for ( const idEvent *event = FastEventQueue.Next(); event != nullptr;
		event = event->eventNode.Next() ) {
		event->SaveHeader( savefile );
		savefile->Write( event->data, event->eventdef->GetArgSize() );
	}
#endif
}

/*
================
idEvent::RestoreHeader

Returns the event in its queue, with room for its arguments
================
*/
idEvent *idEvent::RestoreHeader(
	idRestoreGame *savefile, idLinkList<idEvent> &queue ) {
	idStr name;
	int   argsize;

	if ( FreeEvents.IsListEmpty() ) {
		gameLocal.Error( "idEvent::Restore : No more free events" );
	}

	idEvent *event = FreeEvents.Next();
	event->eventNode.Remove();
	event->eventNode.AddToEnd( queue );

	savefile->ReadInt( event->time );

	// read the event name
	savefile->ReadString( name );
	event->eventdef = idEventDef::FindEvent( name );
	if ( !event->eventdef ) {
		savefile->Error( "idEvent::Restore: unknown event '%s'", name.c_str() );
	}

	// read the classtype
	savefile->ReadString( name );
	event->typeinfo = idClass::GetClass( name );
	if ( !event->typeinfo ) {
		savefile->Error( "idEvent::Restore: unknown class '%s' on event '%s'",
			name.c_str(), event->eventdef->GetName() );
	}

	savefile->ReadObject( event->object );

	// read the args
	savefile->ReadInt( argsize );
	if ( argsize != (int)event->eventdef->GetArgSize() ) {
		savefile->Error( "idEvent::Restore: arg size (%zd) doesn't match "
						 "saved arg size(%d) on event '%s'",
			event->eventdef->GetArgSize(), argsize,
			event->eventdef->GetName() );
	}

	event->AllocData();
	return event;
}

/*
================
idEvent::RestoreArgs
================
*/
void idEvent::RestoreArgs( idRestoreGame *savefile ) {
	const char *format = eventdef->GetArgFormat();

	for ( int i = 0; i < eventdef->GetNumArgs(); i++ ) {
		byte *dataPtr = &data[eventdef->GetArgOffset( i )];

		switch ( format[i] ) {
			case D_EVENT_FLOAT: {
				float value;

				savefile->ReadFloat( value );
				WriteValue( dataPtr, value );
				break;
			}

			case D_EVENT_INTEGER: {
				int value;

				savefile->ReadInt( value );
				WriteValue( dataPtr, value );
				break;
			}

			case D_EVENT_ENTITY:
			case D_EVENT_ENTITY_NULL: {
				idEntityPtr<idEntity> value;

				value.Restore( savefile );
				WriteValue( dataPtr, value );
				break;
			}

			case D_EVENT_VECTOR: {
				idVec3 value;

				savefile->ReadVec3( value );
				WriteValue( dataPtr, value );
				break;
			}

			case D_EVENT_STRING: {
				idStr value;

				savefile->ReadString( value );
				idStr::Copynz( reinterpret_cast<char *>( dataPtr ), value,
					MAX_STRING_LEN );
				break;
			}

			case D_EVENT_TRACE: RestoreTrace( savefile, dataPtr ); break;
		}
	}
}

/*
================
idEvent::Restore
================
*/
void idEvent::Restore( idRestoreGame *savefile ) {
	int num;

	savefile->ReadInt( num );
	for ( int i = 0; i < num; i++ ) {
		RestoreHeader( savefile, EventQueue )->RestoreArgs( savefile );
	}

#ifdef _D3XP
	// Restore the Fast EventQueue
	savefile->ReadInt( num );
	for ( int i = 0; i < num; i++ ) {
		const idEvent *event = RestoreHeader( savefile, FastEventQueue );

		savefile->Read( event->data, event->eventdef->GetArgSize() );
	}
#endif
}

/*
================
idEvent::SaveTrace

idSaveGame has a WriteTrace procedure, but unfortunately idEvent wants the
material string name at the end of the data structure rather than in the middle
================
*/
void idEvent::SaveTrace( idSaveGame *savefile, const byte *data ) {
	const bool valid = ReadValue<bool>( data );

	savefile->WriteBool( valid );
	if ( !valid ) {
		return;
	}

	const auto trace = ReadValue<trace_t>( data + TRACE_OFFSET );

	savefile->WriteFloat( trace.fraction );
	savefile->WriteVec3( trace.endpos );
	savefile->WriteMat3( trace.endAxis );
	savefile->WriteInt( trace.c.type );
	savefile->WriteVec3( trace.c.point );
	savefile->WriteVec3( trace.c.normal );
	savefile->WriteFloat( trace.c.dist );
	savefile->WriteInt( trace.c.contents );
	savefile->WriteInt( trace.c.material != nullptr );
	savefile->WriteInt( trace.c.contents );
	savefile->WriteInt( trace.c.modelFeature );
	savefile->WriteInt( trace.c.trmFeature );
	savefile->WriteInt( trace.c.id );

	if ( trace.c.material ) {
		savefile->Write( data + TRACE_MATERIAL_OFFSET, MAX_STRING_LEN );
	}
}

/*
================
idEvent::RestoreTrace
================
*/
void idEvent::RestoreTrace( idRestoreGame *savefile, byte *data ) {
	bool    valid;
	int     type, hasMaterial;
	trace_t trace = {};

	savefile->ReadBool( valid );
	WriteValue( data, valid );
	if ( !valid ) {
		return;
	}

	savefile->ReadFloat( trace.fraction );
	savefile->ReadVec3( trace.endpos );
	savefile->ReadMat3( trace.endAxis );
	savefile->ReadInt( type );
	savefile->ReadVec3( trace.c.point );
	savefile->ReadVec3( trace.c.normal );
	savefile->ReadFloat( trace.c.dist );
	savefile->ReadInt( trace.c.contents );
	savefile->ReadInt( hasMaterial );
	savefile->ReadInt( trace.c.contents );
	savefile->ReadInt( trace.c.modelFeature );
	savefile->ReadInt( trace.c.trmFeature );
	savefile->ReadInt( trace.c.id );
	trace.c.type = static_cast<contactType_t>( type );

	if ( hasMaterial ) {
		char *name = reinterpret_cast<char *>( data + TRACE_MATERIAL_OFFSET );

		savefile->Read( name, MAX_STRING_LEN );
		name[MAX_STRING_LEN - 1] = '\0';
		trace.c.material = declManager->FindMaterial( name );
	}

	WriteValue( data + TRACE_OFFSET, trace );
}
