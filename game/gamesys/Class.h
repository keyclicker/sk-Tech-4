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

Base class for all game objects.  Provides fast run-time type checking and
run-time instancing of objects.

*/

#pragma once

#include <array>
#include <bit>
#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

class idClass;
class idTypeInfo;

extern const idEventDef EV_Remove;
extern const idEventDef EV_SafeRemove;

// calls the handler of an event on an object
using eventCallback_t = void ( * )( idClass *object, const intptr_t *args );

struct idEventFunc {
	const idEventDef *event;
	eventCallback_t   function;
	const char *argTypes; // what the handler takes, as in an event's format
};

/***********************************************************************

  idEventHandler

  Every handler is a member function with arguments of its own types.
  Call unpacks an event's arguments into them, so a handler is only ever
  called through its real type. WebAssembly traps on anything else.

***********************************************************************/

/*
================
idEventArgType

the letter for a handler's argument in an event's format. Any pointer to
a class may stand for an entity
================
*/
template<typename type>
consteval char idEventArgType() {
	using plain = std::remove_cvref_t<type>;

	if constexpr ( std::is_same_v<plain, float> ) {
		return D_EVENT_FLOAT;
	} else if constexpr ( std::is_integral_v<plain> || std::is_enum_v<plain> ) {
		return D_EVENT_INTEGER;
	} else if constexpr ( std::is_same_v<plain, idVec3>
		|| std::is_same_v<plain, idAngles> ) {
		return D_EVENT_VECTOR;
	} else if constexpr ( std::is_same_v<plain, const char *> ) {
		return D_EVENT_STRING;
	} else if constexpr ( std::is_same_v<plain, const trace_t *>
		|| std::is_same_v<plain, trace_t *> ) {
		return D_EVENT_TRACE;
	} else {
		static_assert(
			std::is_pointer_v<plain>, "events can't carry this type" );
		return D_EVENT_ENTITY;
	}
}

/*
================
idEventArgCast

vectors are passed as pointers, floats as their bits
================
*/
template<typename type>
decltype( auto ) idEventArgCast( intptr_t arg ) {
	if constexpr ( std::is_same_v<std::remove_cvref_t<type>, idAngles> ) {
		// an event has no type for angles, what comes is a vector
		const idVec3 &vec = *reinterpret_cast<const idVec3 *>( arg );
		return idAngles( vec.x, vec.y, vec.z );
	} else if constexpr ( std::is_same_v<std::remove_cv_t<type>, float> ) {
		return std::bit_cast<float>( static_cast<int>( arg ) );
	} else if constexpr ( std::is_reference_v<type> ) {
		return static_cast<type>(
			*reinterpret_cast<std::remove_reference_t<type> *>( arg ) );
	} else if constexpr ( std::is_pointer_v<type> ) {
		return reinterpret_cast<type>( arg );
	} else {
		return static_cast<type>( arg );
	}
}

template<auto handler, class Type, typename... args_t>
struct idEventHandlerOf {
	static constexpr char argTypes[] = { idEventArgType<args_t>()..., '\0' };

	static void Call( idClass *object, const intptr_t *args ) {
		[&]<size_t... i>( std::index_sequence<i...> ) {
			( static_cast<Type *>( object )->*handler )(
				idEventArgCast<args_t>( args[i] )... );
		}( std::index_sequence_for<args_t...>() );
	}
};

template<auto handler>
struct idEventHandler;

template<class Type, typename... args_t, void ( Type::*handler )( args_t... )>
struct idEventHandler<handler> : idEventHandlerOf<handler, Type, args_t...> {};

template<class Type, typename... args_t,
	void ( Type::*handler )( args_t... ) const>
struct idEventHandler<handler> : idEventHandlerOf<handler, Type, args_t...> {};

#define EVENT( event, function )                   \
	{ &( event ), idEventHandler<&function>::Call, \
		idEventHandler<&function>::argTypes },
#define END_CLASS                 \
	{ nullptr, nullptr, nullptr } \
	}                             \
	;

/***********************************************************************

  idEventArg

  An argument on its way to an event: numbers as their bits, the rest as
  pointers. Made from what is passed to PostEventMS and the like.

***********************************************************************/

class idEventArg {
public:
	char     type;
	intptr_t value;

	idEventArg( int data ) : type( D_EVENT_INTEGER ), value( data ) {}
	idEventArg( float data )
		: type( D_EVENT_FLOAT ), value( std::bit_cast<int>( data ) ) {}
	idEventArg( const idVec3 &data ) : idEventArg( D_EVENT_VECTOR, &data ) {}
	idEventArg( const idStr &data )
		: idEventArg( D_EVENT_STRING, data.c_str() ) {}
	idEventArg( const char *data ) : idEventArg( D_EVENT_STRING, data ) {}
	idEventArg( const idEntity *data ) : idEventArg( D_EVENT_ENTITY, data ) {}
	idEventArg( const trace_t *data ) : idEventArg( D_EVENT_TRACE, data ) {}

private:
	idEventArg( char type, const void *data )
		: type( type ), value( reinterpret_cast<intptr_t>( data ) ) {}
};

/***********************************************************************

  idClass

***********************************************************************/

/*
================
CLASS_PROTOTYPE

This macro must be included in the definition of any subclass of idClass.
It prototypes variables used in class instanciation and type checking.
Use this on single inheritance concrete classes only.
================
*/
#define CLASS_PROTOTYPE( nameofclass )    \
public:                                   \
	static idTypeInfo Type;               \
	static idClass *CreateInstance();     \
	idTypeInfo *GetType() const override; \
	static const idEventFunc eventCallbacks[]

/*
================
CLASS_DECLARATION

This macro must be included in the code to properly initialize variables
used in type checking and run-time instanciation.  It also defines the list
of events that the class responds to.  Take special care to ensure that the
proper superclass is indicated or the run-time type information will be
incorrect.  Use this on concrete classes only.
================
*/
#define CLASS_DECLARATION( nameofsuperclass, nameofclass )         \
	idTypeInfo nameofclass::Type( #nameofclass, #nameofsuperclass, \
		nameofclass::eventCallbacks, nameofclass::CreateInstance,  \
		static_cast<void ( idClass::* )()>( &nameofclass::Spawn ), \
		static_cast<void ( idClass::* )( idSaveGame * ) const>(    \
			&nameofclass::Save ),                                  \
		static_cast<void ( idClass::* )( idRestoreGame * )>(       \
			&nameofclass::Restore ) );                             \
	idClass *nameofclass::CreateInstance() {                       \
		return new nameofclass;                                    \
	}                                                              \
	idTypeInfo *nameofclass::GetType() const {                     \
		return &( nameofclass::Type );                             \
	}                                                              \
	const idEventFunc nameofclass::eventCallbacks[] = {
/*
================
ABSTRACT_PROTOTYPE

This macro must be included in the definition of any abstract subclass of
idClass. It prototypes variables used in class instanciation and type checking.
Use this on single inheritance abstract classes only.
================
*/
#define ABSTRACT_PROTOTYPE( nameofclass ) \
public:                                   \
	static idTypeInfo Type;               \
	static idClass *CreateInstance();     \
	idTypeInfo *GetType() const override; \
	static const idEventFunc eventCallbacks[]

/*
================
ABSTRACT_DECLARATION

This macro must be included in the code to properly initialize variables
used in type checking.  It also defines the list of events that the class
responds to.  Take special care to ensure that the proper superclass is
indicated or the run-time tyep information will be incorrect.  Use this
on abstract classes only.
================
*/
#define ABSTRACT_DECLARATION( nameofsuperclass, nameofclass )        \
	idTypeInfo nameofclass::Type( #nameofclass, #nameofsuperclass,   \
		nameofclass::eventCallbacks, nameofclass::CreateInstance,    \
		static_cast<void ( idClass::* )()>( &nameofclass::Spawn ),   \
		static_cast<void ( idClass::* )( idSaveGame * ) const>(      \
			&nameofclass::Save ),                                    \
		static_cast<void ( idClass::* )( idRestoreGame * )>(         \
			&nameofclass::Restore ) );                               \
	idClass *nameofclass::CreateInstance() {                         \
		gameLocal.Error(                                             \
			"Cannot instanciate abstract class %s.", #nameofclass ); \
		return nullptr;                                              \
	}                                                                \
	idTypeInfo *nameofclass::GetType() const {                       \
		return &( nameofclass::Type );                               \
	}                                                                \
	const idEventFunc nameofclass::eventCallbacks[] = {
using classSpawnFunc_t = void ( idClass::* )();

class idSaveGame;
class idRestoreGame;

class idClass {
public:
	// ABSTRACT_PROTOTYPE, but there is nothing to override yet
	static idTypeInfo Type;
	static idClass *CreateInstance();
	virtual idTypeInfo *GetType() const;
	static const idEventFunc eventCallbacks[];

	void *operator new( size_t );
	void operator delete( void * );

	virtual ~idClass();

	void Spawn();
	void CallSpawn();
	bool IsType( const idTypeInfo &c ) const;
	const char *GetClassname() const;
	const char *GetSuperclass() const;

	void Save( idSaveGame *savefile ) const {};
	void Restore( idRestoreGame *savefile ) {};

	bool RespondsTo( const idEventDef &ev ) const;

	// send an event to the object, now or later. False if its class has no
	// handler for it
	template<std::convertible_to<idEventArg>... args_t>
	bool PostEventMS( const idEventDef *ev, int time, const args_t &...args ) {
		return PostEventArgs( ev, time, idEventArgs<args_t...>{ args... } );
	}
	template<std::convertible_to<idEventArg>... args_t>
	bool PostEventSec(
		const idEventDef *ev, float time, const args_t &...args ) {
		return PostEventArgs(
			ev, SEC2MS( time ), idEventArgs<args_t...>{ args... } );
	}
	template<std::convertible_to<idEventArg>... args_t>
	bool ProcessEvent( const idEventDef *ev, const args_t &...args ) {
		return ProcessEventArgs( ev, idEventArgs<args_t...>{ args... } );
	}

	bool ProcessEventArgPtr( const idEventDef *ev, const intptr_t *data );
	void CancelEvents( const idEventDef *ev );

	void Event_Remove();

	// Static functions
	static void Init();
	static void Shutdown();
	static idTypeInfo *GetClass( const char *name );
	static void DisplayInfo_f( const idCmdArgs &args );
	static void ListClasses_f( const idCmdArgs &args );
	static idClass *CreateInstance( const char *name );
	static int GetNumTypes() { return types.Num(); }
	static int GetTypeNumBits() { return typeNumBits; }
	static idTypeInfo *GetType( int num );

private:
	classSpawnFunc_t CallSpawnFunc( idTypeInfo *cls );

	template<typename... args_t>
	using idEventArgs = std::array<idEventArg, sizeof...( args_t )>;

	bool PostEventArgs(
		const idEventDef *ev, int time, std::span<const idEventArg> args );
	bool ProcessEventArgs(
		const idEventDef *ev, std::span<const idEventArg> args );

	void Event_SafeRemove();

	static bool                 initialized;
	static idList<idTypeInfo *> types;
	static idList<idTypeInfo *> typenums;
	static int                  typeNumBits;
	static int                  memused;
	static int                  numobjects;
};

/***********************************************************************

  idTypeInfo

***********************************************************************/

// What the game knows about a class at run time: its name, its superclass, how
// to make an object of it and which events it handles. CLASS_DECLARATION makes
// a global one for each class. They have to be there before idClass::Init,
// which numbers them so that IsType is two comparisons.
class idTypeInfo {
public:
	const char *classname;
	const char *superclass;
	idClass *( *CreateInstance )();
	void ( idClass::*Spawn )();
	void ( idClass::*Save )( idSaveGame *savefile ) const;
	void ( idClass::*Restore )( idRestoreGame *savefile );

	const idEventFunc     *eventCallbacks;
	const eventCallback_t *eventMap; // by event number
	idTypeInfo            *super;
	idTypeInfo            *next;
	int                    typeNum;
	int                    lastChild;

	idHierarchy<idTypeInfo> node;

	idTypeInfo( const char *classname, const char *superclass,
		const idEventFunc *eventCallbacks, idClass *( *CreateInstance )(),
		void ( idClass::*Spawn )(),
		void ( idClass::*Save )( idSaveGame *savefile ) const,
		void ( idClass::*Restore )( idRestoreGame *savefile ) );

	void Init();
	void Shutdown();

	bool IsType( const idTypeInfo &superclass ) const;
	bool RespondsTo( const idEventDef &ev ) const;

private:
	// empty if the class handles no more events than its superclass
	std::unique_ptr<eventCallback_t[]> ownEventMap;
};

/*
================
idTypeInfo::IsType

Checks if the object's class is a subclass of the class defined by the
passed in idTypeInfo.
================
*/
ID_INLINE bool idTypeInfo::IsType( const idTypeInfo &type ) const {
	return ( ( typeNum >= type.typeNum ) && ( typeNum <= type.lastChild ) );
}

/*
================
idTypeInfo::RespondsTo
================
*/
ID_INLINE bool idTypeInfo::RespondsTo( const idEventDef &ev ) const {
	assert( idEvent::initialized );
	return eventMap[ev.GetEventNum()] != nullptr;
}

/*
================
idClass::IsType

Checks if the object's class is a subclass of the class defined by the
passed in idTypeInfo.
================
*/
ID_INLINE bool idClass::IsType( const idTypeInfo &superclass ) const {
	return GetType()->IsType( superclass );
}

/*
================
idClass::RespondsTo
================
*/
ID_INLINE bool idClass::RespondsTo( const idEventDef &ev ) const {
	return GetType()->RespondsTo( ev );
}
