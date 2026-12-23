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

Base class for all C++ objects.  Provides fast run-time type checking and
run-time instancing of objects.

*/

#include "../../idlib/precompiled.h"

#include "../Game_local.h"

/***********************************************************************

  idTypeInfo

***********************************************************************/

// this is the head of a singly linked list of all the idTypes
static idTypeInfo             *typelist = nullptr;
static idHierarchy<idTypeInfo> classHierarchy;
static int                     eventCallbackMemory = 0;

/*
================
idTypeInfo::idClassType()

Constructor for class.  Should only be called from CLASS_DECLARATION macro.
Handles linking class definition into class hierarchy.  This should only happen
at startup as idTypeInfos are statically defined.  Since static variables can be
initialized in any order, the constructor must handle the case that subclasses
are initialized before superclasses.
================
*/
idTypeInfo::idTypeInfo( const char *classname, const char *superclass,
	const idEventFunc *eventCallbacks, idClass *( *CreateInstance )(),
	void ( idClass::*Spawn )(),
	void ( idClass::*Save )( idSaveGame *savefile ) const,
	void ( idClass::*Restore )( idRestoreGame *savefile ) ) {
	idTypeInfo  *type;
	idTypeInfo **insert;

	this->classname = classname;
	this->superclass = superclass;
	this->eventCallbacks = eventCallbacks;
	this->eventMap = nullptr;
	this->Spawn = Spawn;
	this->Save = Save;
	this->Restore = Restore;
	this->CreateInstance = CreateInstance;
	this->super = idClass::GetClass( superclass );
	typeNum = 0;
	lastChild = 0;

	// Check if any subclasses were initialized before their superclass
	for ( type = typelist; type != nullptr; type = type->next ) {
		if ( ( type->super == nullptr )
			&& !idStr::Cmp( type->superclass, this->classname )
			&& idStr::Cmp( type->classname, "idClass" ) ) {
			type->super = this;
		}
	}

	// Insert sorted
	for ( insert = &typelist; *insert; insert = &( *insert )->next ) {
		assert( idStr::Cmp( classname, ( *insert )->classname ) );
		if ( idStr::Cmp( classname, ( *insert )->classname ) < 0 ) {
			next = *insert;
			*insert = this;
			break;
		}
	}
	if ( !*insert ) {
		*insert = this;
		next = nullptr;
	}
}

/*
================
idTypeInfo::Init

Initializes the event callback table for the class.  Creates a
table for fast lookups of event functions.  Should only be called once.
================
*/
void idTypeInfo::Init() {
	idTypeInfo *c;

	if ( eventMap ) {
		// we've already been initialized by a subclass
		return;
	}

	// make sure our superclass is initialized first
	if ( super && !super->eventMap ) {
		super->Init();
	}

	// add to our node hierarchy
	if ( super ) {
		node.ParentTo( super->node );
	} else {
		node.ParentTo( classHierarchy );
	}
	node.SetOwner( this );

	// keep track of the number of children below each class
	for ( c = super; c != nullptr; c = c->super ) {
		c->lastChild++;
	}

	// if we're not adding any new event callbacks, we can just use our
	// superclass's table
	if ( !eventCallbacks->event && super ) {
		eventMap = super->eventMap;
		return;
	}

	// Allocate our new table.  It has to have as many entries as there
	// are events.  NOTE: could save some space by keeping track of the maximum
	// event that the class responds to and doing range checking.
	const int num = idEventDef::NumEventCommands();
	ownEventMap = std::make_unique<eventCallback_t[]>( num );
	eventMap = ownEventMap.get();
	eventCallbackMemory += sizeof( eventCallback_t ) * num;

	// go through the inheritence order and copies the event callback function
	// into a list indexed by the event number.  This allows fast lookups of
	// event functions.
	for ( c = this; c != nullptr; c = c->super ) {
		// go through each entry until we hit the NULL terminator
		for ( const idEventFunc *def = c->eventCallbacks; def->event; def++ ) {
			eventCallback_t &callback = ownEventMap[def->event->GetEventNum()];

			// the subclass's event callbacks override the superclass's
			if ( callback ) {
				continue;
			}
			callback = def->function;

			if ( !def->event->TakesArgs( def->argTypes ) ) {
				gameLocal.Error(
					"%s: handler of event '%s' takes '%s', not '%s'",
					c->classname, def->event->GetName(), def->argTypes,
					def->event->GetArgFormat() );
			}
		}
	}
}

/*
================
idTypeInfo::Shutdown

Should only be called when DLL or EXE is being shutdown.
Although it cleans up any allocated memory, it doesn't bother to remove itself
from the class list since the program is shutting down.
================
*/
void idTypeInfo::Shutdown() {
	// free up the memory used for event lookups
	ownEventMap.reset();
	eventMap = nullptr;
	typeNum = 0;
	lastChild = 0;
}

/***********************************************************************

  idClass

***********************************************************************/

const idEventDef EV_Remove( "<immediateremove>", nullptr );
const idEventDef EV_SafeRemove( "remove", nullptr );

ABSTRACT_DECLARATION( NULL, idClass )
	EVENT( EV_Remove, idClass::Event_Remove )
	EVENT( EV_SafeRemove, idClass::Event_SafeRemove )
END_CLASS

// alphabetical order
idList<idTypeInfo *> idClass::types;
// typenum order
idList<idTypeInfo *> idClass::typenums;

bool idClass::initialized = false;
int  idClass::typeNumBits = 0;
int  idClass::memused = 0;
int  idClass::numobjects = 0;

/*
================
idClass::CallSpawn
================
*/
void idClass::CallSpawn() {
	idTypeInfo *type;

	type = GetType();
	CallSpawnFunc( type );
}

/*
================
idClass::CallSpawnFunc
================
*/
classSpawnFunc_t idClass::CallSpawnFunc( idTypeInfo *cls ) {
	classSpawnFunc_t func;

	if ( cls->super ) {
		func = CallSpawnFunc( cls->super );
		if ( func == cls->Spawn ) {
			// don't call the same function twice in a row.
			// this can happen when subclasses don't have their own spawn
			// function.
			return func;
		}
	}

	( this->*cls->Spawn )();

	return cls->Spawn;
}

/*
================
idClass::Spawn
================
*/
void idClass::Spawn() {}

/*
================
idClass::~idClass

Destructor for object.  Cancels any events that depend on this object.
================
*/
idClass::~idClass() {
	idEvent::CancelEvents( this );
}

/*
================
idClass::DisplayInfo_f
================
*/
void idClass::DisplayInfo_f( const idCmdArgs &args ) {
	gameLocal.Printf( "Class memory status: %i bytes allocated in %i objects\n",
		memused, numobjects );
}

/*
================
idClass::ListClasses_f
================
*/
void idClass::ListClasses_f( const idCmdArgs &args ) {
	int         i;
	idTypeInfo *type;

	gameLocal.Printf( "%-24s %-24s %-6s %-6s\n", "Classname", "Superclass",
		"Type", "Subclasses" );
	gameLocal.Printf( "--------------------------------------------------------"
					  "--------------\n" );

	for ( i = 0; i < types.Num(); i++ ) {
		type = types[i];
		gameLocal.Printf( "%-24s %-24s %6d %6d\n", type->classname,
			type->superclass, type->typeNum, type->lastChild - type->typeNum );
	}

	gameLocal.Printf( "...%d classes", types.Num() );
}

/*
================
idClass::CreateInstance
================
*/
idClass *idClass::CreateInstance( const char *name ) {
	const idTypeInfo *type;
	idClass          *obj;

	type = idClass::GetClass( name );
	if ( !type ) {
		return nullptr;
	}

	obj = type->CreateInstance();
	return obj;
}

/*
================
idClass::Init

Should be called after all idTypeInfos are initialized, so must be called
manually upon game code initialization.  Tells all the idTypeInfos to initialize
their event callback table for the associated class.  This should only be called
once during the execution of the program or DLL.
================
*/
void idClass::Init() {
	idTypeInfo *c;
	int         num;

	gameLocal.Printf( "Initializing class hierarchy\n" );

	if ( initialized ) {
		gameLocal.Printf( "...already initialized\n" );
		return;
	}

	// init the event callback tables for all the classes
	for ( c = typelist; c != nullptr; c = c->next ) {
		c->Init();
	}

	// number the types according to the class hierarchy so we can quickly
	// determine if a class is a subclass of another
	num = 0;
	for ( c = classHierarchy.GetNext(); c != nullptr;
		c = c->node.GetNext(), num++ ) {
		c->typeNum = num;
		c->lastChild += num;
	}

	// number of bits needed to send types over network
	typeNumBits = idMath::BitsForInteger( num );

	// create a list of the types so we can do quick lookups
	// one list in alphabetical order, one in typenum order
	types.SetGranularity( 1 );
	types.SetNum( num );
	typenums.SetGranularity( 1 );
	typenums.SetNum( num );
	num = 0;
	for ( c = typelist; c != nullptr; c = c->next, num++ ) {
		types[num] = c;
		typenums[c->typeNum] = c;
	}

	initialized = true;

	gameLocal.Printf( "...%i classes, %i bytes for event callbacks\n",
		types.Num(), eventCallbackMemory );
}

/*
================
idClass::Shutdown
================
*/
void idClass::Shutdown() {
	idTypeInfo *c;

	for ( c = typelist; c != nullptr; c = c->next ) {
		c->Shutdown();
	}
	types.Clear();
	typenums.Clear();

	initialized = false;
}

// the size of an object is kept in front of it, which must not cost it its
// alignment
static constexpr size_t OBJECT_HEADER_SIZE = alignof( max_align_t );

/*
================
idClass::new
================
*/
void *idClass::operator new( size_t s ) {
	s += OBJECT_HEADER_SIZE;

	byte *header = static_cast<byte *>( Mem_Alloc( s ) );
	*reinterpret_cast<size_t *>( header ) = s;
	memused += s;
	numobjects++;

	return header + OBJECT_HEADER_SIZE;
}

/*
================
idClass::delete
================
*/
void idClass::operator delete( void *ptr ) {
	if ( !ptr ) {
		return;
	}

	byte *header = static_cast<byte *>( ptr ) - OBJECT_HEADER_SIZE;
	memused -= *reinterpret_cast<size_t *>( header );
	numobjects--;
	Mem_Free( header );
}

/*
================
idClass::GetClass

Returns the idTypeInfo for the name of the class passed in.  This is a static
function so it must be called as idClass::GetClass( classname )
================
*/
idTypeInfo *idClass::GetClass( const char *name ) {
	idTypeInfo *c;
	int         order;
	int         mid;
	int         min;
	int         max;

	if ( !initialized ) {
		// idClass::Init hasn't been called yet, so do a slow lookup
		for ( c = typelist; c != nullptr; c = c->next ) {
			if ( !idStr::Cmp( c->classname, name ) ) {
				return c;
			}
		}
	} else {
		// do a binary search through the list of types
		min = 0;
		max = types.Num() - 1;
		while ( min <= max ) {
			mid = ( min + max ) / 2;
			c = types[mid];
			order = idStr::Cmp( c->classname, name );
			if ( !order ) {
				return c;
			} else if ( order > 0 ) {
				max = mid - 1;
			} else {
				min = mid + 1;
			}
		}
	}

	return nullptr;
}

/*
================
idClass::GetType
================
*/
idTypeInfo *idClass::GetType( const int typeNum ) {
	idTypeInfo *c;

	if ( !initialized ) {
		for ( c = typelist; c != nullptr; c = c->next ) {
			if ( c->typeNum == typeNum ) {
				return c;
			}
		}
	} else if ( ( typeNum >= 0 ) && ( typeNum < types.Num() ) ) {
		return typenums[typeNum];
	}

	return nullptr;
}

/*
================
idClass::GetClassname

Returns the text classname of the object.
================
*/
const char *idClass::GetClassname() const {
	idTypeInfo *type;

	type = GetType();
	return type->classname;
}

/*
================
idClass::GetSuperclass

Returns the text classname of the superclass.
================
*/
const char *idClass::GetSuperclass() const {
	idTypeInfo *cls;

	cls = GetType();
	return cls->superclass;
}

/*
================
idClass::CancelEvents
================
*/
void idClass::CancelEvents( const idEventDef *ev ) {
	idEvent::CancelEvents( this, ev );
}

/*
================
idClass::PostEventArgs
================
*/
bool idClass::PostEventArgs(
	const idEventDef *ev, int time, std::span<const idEventArg> args ) {
	assert( ev );

	if ( !idEvent::initialized ) {
		return false;
	}

	const idTypeInfo *c = GetType();
	if ( !c->RespondsTo( *ev ) ) {
		// we don't respond to this event, so ignore it
		return false;
	}

	// we service events on the client to avoid any bad code filling up the
	// event pool we don't want them processed usually, unless when the map is
	// (re)loading. we allow threads to run fine, though.
	if ( gameLocal.isClient && ( gameLocal.GameState() != GAMESTATE_STARTUP )
		&& !IsType( idThread::Type ) ) {
		return true;
	}

	idEvent::Alloc( ev, args )->Schedule( this, c, time );

	return true;
}

/*
================
idClass::ProcessEventArgs
================
*/
bool idClass::ProcessEventArgs(
	const idEventDef *ev, std::span<const idEventArg> args ) {
	assert( ev );

	if ( !RespondsTo( *ev ) ) {
		// we don't respond to this event, so ignore it
		return false;
	}

	intptr_t data[D_EVENT_MAXARGS];
	idEvent::CopyArgs( ev, args, data );
	ProcessEventArgPtr( ev, data );

	return true;
}

/*
================
idClass::ProcessEventArgPtr
================
*/
bool idClass::ProcessEventArgPtr( const idEventDef *ev, const intptr_t *data ) {
	assert( ev );
	assert( idEvent::initialized );

#ifdef _D3XP
	SetTimeState ts;

	if ( IsType( idEntity::Type ) ) {
		idEntity *ent = (idEntity *)this;
		ts.PushState( ent->timeGroup );
	}
#endif

	if ( g_debugTriggers.GetBool() && ( ev == &EV_Activate )
		&& IsType( idEntity::Type ) ) {
		const idEntity *ent = reinterpret_cast<const idEntity *>( data[0] );
		gameLocal.Printf( "%d: '%s' activated by '%s'\n", gameLocal.framenum,
			static_cast<idEntity *>( this )->GetName(),
			ent ? ent->GetName() : "NULL" );
	}

	const eventCallback_t callback = GetType()->eventMap[ev->GetEventNum()];
	if ( !callback ) {
		// we don't respond to this event, so ignore it
		return false;
	}

	callback( this, data );

	return true;
}

/*
================
idClass::Event_Remove
================
*/
void idClass::Event_Remove() {
	delete this;
}

/*
================
idClass::Event_SafeRemove
================
*/
void idClass::Event_SafeRemove() {
	// Forces the remove to be done at a safe time
	PostEventMS( &EV_Remove, 0 );
}
