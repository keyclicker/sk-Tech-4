// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include <deque>
#include <expected>

#include "../Game_local.h"
#include "EntityState.h"
#include "SysCmds.h"

/*
==============================================================================

    What a program asks the game that controls it

    The engine hands over what it can't answer itself, see
    framework/RemoteControl.h. Names, parameters and results are those of the
    operations of the editing API.

==============================================================================
*/

using requestResult_t = std::expected<idJson, idJson>; // or an error

static std::unexpected<idJson> Fail( const char *code, const idStr &message,
	const char *hint = "", idJson details = {} ) {
	idJson error = idJson::Object( {
		{ "code", code },
		{ "message", message },
	} );

	if ( hint[0] ) {
		error.Set( "hint", hint );
	}
	if ( !details.IsNull() ) {
		error.Set( "details", std::move( details ) );
	}
	return std::unexpected( std::move( error ) );
}

// engine text, empty if it isn't there
static std::string TextParm( const idJson &parms, const char *name ) {
	const idJson *value = parms.Find( name );

	return value ? value->GetText().value_or( "" ) : "";
}

/*
================
FindEntity

`player` is the player, whatever name the game gave him
================
*/
static std::expected<idEntity *, idJson> FindEntity( const idJson &parms ) {
	const std::string name = TextParm( parms, "entity" );

	if ( idEntity *entity = gameLocal.FindEntity( name.c_str() ) ) {
		return entity;
	}
	if ( name == "player" && gameLocal.GetLocalPlayer() ) {
		return gameLocal.GetLocalPlayer();
	}
	return Fail( "not-found",
		va( "there is no entity \"%s\" in the game", name.c_str() ),
		"`game.find` lists those that there are. One that was removed is "
		"gone" );
}

/*
================
GameState
================
*/
static requestResult_t GameState( const idJson & ) {
	const bool hasMap = gameLocal.GameState() == GAMESTATE_ACTIVE;
	idJson     state = idJson::Object( { { "map", idJson() } } );

	if ( !hasMap ) {
		return state;
	}

	// as the commands and operations want it
	idStr map = gameLocal.GetMapName();
	map.StripLeadingOnce( "maps/" );
	map.StripFileExtension();

	state.Set( "map", map );
	state.Set( "tic", gameLocal.framenum );
	state.Set( "time", gameLocal.time );
	state.Set( "cinematic", gameLocal.inCinematic );
	if ( const idPlayer *player = gameLocal.GetLocalPlayer() ) {
		const idAngles &view = player->viewAngles;

		state.Set( "player",
			idJson::Object( {
				{ "name", player->name },
				{ "origin", player->GetPhysics()->GetOrigin() },
				{ "view",
					idJson::Array( { view.pitch, view.yaw, view.roll } ) },
				{ "health", player->health },
				{ "armor", player->inventory.armor },
				{ "weapon", player->GetCurrentWeapon() },
			} ) );
	}
	return state;
}

/*
================
GameFind
================
*/
static requestResult_t GameFind( const idJson &parms ) {
	const std::string classPattern = TextParm( parms, "class" );
	const std::string namePattern = TextParm( parms, "name" );
	const idJson     *near = parms.Find( "near" );
	const idJson     *radius = parms.Find( "radius" );
	const idJson     *limit = parms.Find( "limit" );

	const auto fits = []( const std::string &pattern, const char *text ) {
		return pattern.empty() || idStr::Filter( pattern.c_str(), text, false );
	};

	idVec3 center = vec3_origin;
	if ( near ) {
		for ( int i = 0; i < 3; i++ ) {
			center[i] = near->GetArray().at( i ).GetNumber();
		}
	}

	const auto distance = [&]( const idEntity *entity ) {
		return ( entity->GetPhysics()->GetOrigin() - center ).Length();
	};

	std::vector<idEntity *> found;
	for ( idEntity *entity : gameLocal.entities ) {
		if ( !entity || !fits( namePattern, entity->name )
			|| ( !fits( classPattern, entity->GetEntityDefName() )
				&& !fits( classPattern, entity->GetClassname() ) ) ) {
			continue;
		}

		if ( near && radius && distance( entity ) > radius->GetNumber() ) {
			continue;
		}
		found.push_back( entity );
	}
	if ( near ) {
		std::ranges::stable_sort( found, {}, distance );
	}

	const size_t total = found.size();
	const size_t most = limit ? Max( 0, (int)limit->GetNumber() ) : 0;
	if ( most && total > most ) {
		found.resize( most );
	}

	idJson entities = idJson::Array();
	for ( idEntity *entity : found ) {
		entities.Append( EntityState_Summary( entity ) );
	}
	return idJson::Object( {
		{ "entities", std::move( entities ) },
		{ "total", total },
	} );
}

/*
================
Screens

Where the surfaces of a model with a GUI are: one looks there to press
something
================
*/
static idJson Screens( idEntity *entity ) {
	const renderEntity_t *render = entity->GetRenderEntity();
	idJson                places = idJson::Array();

	if ( !render || !render->hModel ) {
		return places;
	}

	for ( int i = 0; i < render->hModel->NumSurfaces(); i++ ) {
		const modelSurface_t *surface = render->hModel->Surface( i );

		if ( surface->geometry && surface->shader->HasGui() ) {
			places.Append( render->origin
				+ surface->geometry->bounds.GetCenter() * render->axis );
		}
	}
	return places;
}

/*
================
GameGet
================
*/
static requestResult_t GameGet( const idJson &parms ) {
	return FindEntity( parms ).transform( [&]( idEntity *entity ) {
		const idJson *physics = parms.Find( "physics" );
		idJson        json = EntityState_ToJson( entity );

		if ( idJson screens = Screens( entity ); !screens.GetArray().empty() ) {
			json.Set( "screens", std::move( screens ) );
		}
		if ( physics && physics->GetBool() ) {
			json.Set( "physics", EntityState_Physics( entity->GetPhysics() ) );
		}
		return json;
	} );
}

/*
================
GameTrigger
================
*/
static requestResult_t GameTrigger( const idJson &parms ) {
	return FindEntity( parms ).transform( []( idEntity *entity ) {
		const idStr name = entity->name;

		// it may remove itself
		TriggerEntity( entity, gameLocal.GetLocalPlayer() );
		return idJson::Object( { { "entity", name } } );
	} );
}

/*
==============================================================================

    Events

==============================================================================
*/

// The arguments of an event, and the memory of what they point to
struct eventArguments_t {
	std::vector<idEventArg> list;
	std::deque<idVec3>      vectors;
	std::deque<idStr>       strings;
};

/*
================
ParseNumbers

As many as were asked for and nothing else
================
*/
static bool ParseNumbers( const std::string &text, float *numbers, int count ) {
	const char *at = text.c_str();

	for ( int i = 0; i < count; i++ ) {
		char *end;
		numbers[i] = strtof( at, &end );
		if ( end == at ) {
			return false;
		}
		at = end;
	}
	return at[strspn( at, " " )] == '\0';
}

/*
================
ParseArgument

A text as what the event wants, false if it is none
================
*/
static bool ParseArgument(
	char type, const std::string &text, eventArguments_t &arguments ) {
	idVec3 numbers;

	switch ( type ) {
		case D_EVENT_INTEGER:
			if ( !ParseNumbers( text, numbers.ToFloatPtr(), 1 ) ) {
				return false;
			}
			arguments.list.emplace_back( idMath::Ftoi( numbers.x ) );
			return true;

		case D_EVENT_FLOAT:
			if ( !ParseNumbers( text, numbers.ToFloatPtr(), 1 ) ) {
				return false;
			}
			arguments.list.emplace_back( numbers.x );
			return true;

		case D_EVENT_VECTOR:
			if ( !ParseNumbers( text, numbers.ToFloatPtr(), 3 ) ) {
				return false;
			}
			arguments.list.emplace_back(
				arguments.vectors.emplace_back( numbers ) );
			return true;

		case D_EVENT_STRING:
			arguments.list.emplace_back(
				arguments.strings.emplace_back( text.c_str() ) );
			return true;

		case D_EVENT_ENTITY:
		case D_EVENT_ENTITY_NULL: {
			const auto entity =
				FindEntity( idJson::Object( { { "entity", text } } ) );
			if ( !entity ) {
				return false;
			}
			arguments.list.emplace_back( *entity );
			return true;
		}

		default: return false; // a trace has no text
	}
}

static const char *ArgumentName( char type ) {
	switch ( type ) {
		case D_EVENT_INTEGER: return "whole number";
		case D_EVENT_FLOAT: return "number";
		case D_EVENT_VECTOR: return "vector";
		case D_EVENT_STRING: return "text";
		case D_EVENT_ENTITY:
		case D_EVENT_ENTITY_NULL: return "entity";
		default: return "trace";
	}
}

/*
================
ReturnedValue

What the event left for the script that would have called it
================
*/
static idJson ReturnedValue( char type ) {
	const idProgram &program = gameLocal.program;

	switch ( type ) {
		case D_EVENT_INTEGER: // scripts have no other numbers than floats
		case D_EVENT_FLOAT: return program.GetReturnedFloat();
		case D_EVENT_VECTOR: return program.GetReturnedVector();
		case D_EVENT_STRING: return program.GetReturnedString();

		case D_EVENT_ENTITY:
		case D_EVENT_ENTITY_NULL: {
			const idEntity *entity = program.GetReturnedEntity();
			return entity ? idJson( entity->name ) : idJson();
		}

		default: return {};
	}
}

/*
================
EventNames

Those of an entity
================
*/
static idJson EventNames( const idEntity *entity ) {
	idJson names = idJson::Array();

	for ( int i = 0; i < idEventDef::NumEventCommands(); i++ ) {
		const idEventDef *event = idEventDef::GetEventCommand( i );
		if ( event->GetName()[0] != '<' && entity->RespondsTo( *event ) ) {
			names.Append( event->GetName() );
		}
	}
	return names;
}

/*
================
GameCall
================
*/
static requestResult_t GameCall( const idJson &parms ) {
	const auto entity = FindEntity( parms );
	if ( !entity ) {
		return std::unexpected( entity.error() );
	}

	const std::string name = TextParm( parms, "event" );
	const idEventDef *event = idEventDef::FindEvent( name.c_str() );
	if ( !event || !( *entity )->RespondsTo( *event ) ) {
		return Fail( "not-found",
			va( "%s \"%s\" has no event \"%s\"", ( *entity )->GetClassname(),
				( *entity )->name.c_str(), name.c_str() ),
			"`events` in the details are those that it has",
			idJson::Object( { { "events", EventNames( *entity ) } } ) );
	}

	const idJson         *given = parms.Find( "arguments" );
	const idJson::array_t texts = given ? given->GetArray() : idJson::array_t();
	const std::string_view format = event->GetArgFormat();
	eventArguments_t       arguments;
	bool                   fits = texts.size() == format.size();

	for ( size_t i = 0; fits && i < format.size(); i++ ) {
		fits = ParseArgument(
			format[i], texts[i].GetText().value_or( "" ), arguments );
	}
	if ( !fits ) {
		idStr wanted;
		for ( const char type : format ) {
			wanted += wanted.IsEmpty() ? "" : ", ";
			wanted += ArgumentName( type );
		}
		return Fail( "invalid-parameter",
			va( "\"%s\" takes the arguments ( %s )", name.c_str(),
				wanted.c_str() ) );
	}

	// it may remove the entity
	intptr_t data[D_EVENT_MAXARGS];
	idEvent::CopyArgs( event, arguments.list, data );
	( *entity )->ProcessEventArgPtr( event, data );

	return idJson::Object( {
		{ "returned", ReturnedValue( event->GetReturnType() ) },
	} );
}

/*
================
idGameEditLocal::HandleRequest
================
*/
void idGameEditLocal::HandleRequest(
	const char *operation, const char *parms, idStr &answer ) {
	const struct {
		const char *operation;
		bool        needsMap;
		requestResult_t ( *function )( const idJson &parms );
	} requests[] = {
		{ "game.state", false, GameState },
		{ "game.find", true, GameFind },
		{ "game.get", true, GameGet },
		{ "game.trigger", true, GameTrigger },
		{ "game.call", true, GameCall },
	};

	const auto handle = [&]() -> requestResult_t {
		for ( const auto &request : requests ) {
			if ( idStr::Cmp( operation, request.operation ) != 0 ) {
				continue;
			}
			if ( request.needsMap
				&& gameLocal.GameState() != GAMESTATE_ACTIVE ) {
				return Fail( "not-found", "the game has no map loaded",
					"`game.start` takes a `map`. A game that had one leaves "
					"it for the menu after the death of the player, and at "
					"the end of the last level" );
			}
			return request.function( idJson::Parse( parms ).value() );
		}
		return Fail( "unknown-operation",
			va( "the game doesn't know \"%s\"", operation ) );
	};

	requestResult_t result = handle();
	idJson          json = idJson::Object();
	if ( result ) {
		json.Set( "result", *std::move( result ) );
	} else {
		json.Set( "error", std::move( result ).error() );
	}
	answer = json.Write().c_str();
}
