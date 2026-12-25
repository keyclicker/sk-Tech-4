// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGameCheck.h"
#include "EditGameOutput.h"
#include "EditSession.h"
#include "Operations.h"

namespace fs = std::filesystem;

/*
==============================================================================

    Start and stop

==============================================================================
*/

// The first command of a player turns `in_freeLook` on, for which the game
// centers the view. That takes 200 ms, and would undo what the first input says
constexpr int SETTLE_TICS = 15;

/*
================
GameStart
================
*/
static editResult_t<idJson> GameStart(
	idEditSession &session, const idEditParms &parms ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}

	for ( const char *name : { "width", "height" } ) {
		if ( parms.GetInteger( name ) < 1 || parms.GetInteger( name ) > 8192 ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				std::string( "\"" ) + name + "\" has to be from 1 to 8192" );
		}
	}

	const std::string draw = parms.GetString( "draw" );
	const auto        started = session.StartGame( {
			   .map = parms.Has( "map" ) ? parms.GetString( "map" )
										 : ( *project )->startMap,
			   .variables = parms.GetKeys( "cvars" ),
			   .draw = draw == "gl"   ? GAME_DRAWS_GL
				   : draw == "webgpu" ? GAME_DRAWS_WEBGPU
									  : GAME_DRAWS_NOTHING,
			   .width = parms.GetInteger( "width" ),
			   .height = parms.GetInteger( "height" ),
			   .timeout = parms.GetNumber( "timeout" ),
    } );
	if ( !started ) {
		return std::unexpected( started.error() );
	}
	const std::string map = ( *started )->GetSetup().map;
	const std::string log = ( *started )->GetLog().string();

	// an error on the way is the answer, though a menu may be there
	auto state = session.AskGame( "game.state", idJson::Object() );
	if ( !state ) {
		session.DropGame();

		editError_t failure = state.error();
		if ( failure.details.IsNull() ) {
			failure.details = idJson::Object();
		}
		failure.details.Set( "log", idJson::FromUTF8( log ) );
		return std::unexpected( std::move( failure ) );
	}

	// there is no error, only a line that says so and the menu
	if ( !map.empty() && state->Find( "map" )->IsNull() ) {
		if ( const auto stopped = session.StopGame(); !stopped ) {
			return std::unexpected( stopped.error() );
		}

		idEditGameOutput output;
		output.ReadFile( log );
		editError_t failure =
			output.Explain( { PROCESS_EXITED } )
				.value_or( editError_t{ .code = EDIT_GAME_FAILED,
					.message = "the map \"" + map + "\" didn't load" } );
		failure.details =
			idJson::Object( { { "log", idJson::FromUTF8( log ) } } );
		return std::unexpected( std::move( failure ) );
	}

	if ( !map.empty() ) {
		state = session.AskGame(
			"game.step", idJson::Object( { { "tics", SETTLE_TICS } } ) );
		if ( !state ) {
			return state;
		}
	}
	state->Set( "log", idJson::FromUTF8( log ) );
	return state;
}

/*
================
GameStop
================
*/
static editResult_t<idJson> GameStop(
	idEditSession &session, const idEditParms &parms ) {
	return session.StopGame().transform( [] { return idJson::Object(); } );
}

/*
==============================================================================

    Tics

==============================================================================
*/

/*
================
Step
================
*/
static editResult_t<idJson> Step( idEditSession &session, int tics ) {
	const auto tic = []( const idJson &state ) {
		const idJson *number = state.Find( "tic" );
		return number ? number->GetNumber() : 0.0;
	};

	const auto before = session.AskGame( "game.state", idJson::Object() );
	if ( !before ) {
		return before;
	}

	auto after =
		session.AskGame( "game.step", idJson::Object( { { "tics", tics } } ) );
	if ( after && tic( *before ) == tic( *after )
		&& *before->Find( "map" ) == *after->Find( "map" ) ) {
		session.AddWarning( "the game stands still, as no map is loaded or a "
							"menu is open" );
	}
	return after;
}

/*
================
GameStep
================
*/
static editResult_t<idJson> GameStep(
	idEditSession &session, const idEditParms &parms ) {
	const int tics = parms.GetInteger( "tics" );
	if ( tics < 1 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"tics\" has to be 1 or more" );
	}
	return Step( session, tics );
}

/*
================
FailedCheck
================
*/
static std::unexpected<editError_t> FailedCheck(
	const idEditParms &parms, const editFinding_t &finding, int tics ) {
	editError_t error = { .code = EDIT_CHECK_FAILED,
		.message = finding.text,
		.details = idJson::Object( { { "value", finding.value } } ) };

	if ( tics ) {
		error.message =
			"after " + std::to_string( tics ) + " tics " + finding.text;
		error.details.Set( "tics", tics );
	}
	return std::unexpected( std::move( error ) );
}

/*
================
GameCheck
================
*/
static editResult_t<idJson> GameCheck(
	idEditSession &session, const idEditParms &parms ) {
	return CheckGame( session, parms )
		.and_then( [&]( const editFinding_t &finding ) -> editResult_t<idJson> {
			if ( !finding.holds ) {
				return FailedCheck( parms, finding, 0 );
			}
			return idJson::Object( { { "value", finding.value } } );
		} );
}

/*
================
GameWait
================
*/
static editResult_t<idJson> GameWait(
	idEditSession &session, const idEditParms &parms ) {
	const int limit = parms.GetInteger( "tics" );
	if ( limit < 1 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"tics\" has to be 1 or more" );
	}

	for ( int tics = 0;; tics++ ) {
		const auto finding = CheckGame( session, parms );
		if ( !finding ) {
			return std::unexpected( finding.error() );
		}
		if ( finding->holds ) {
			return idJson::Object( {
				{ "tics", tics },
				{ "value", finding->value },
			} );
		}
		if ( tics == limit ) {
			return FailedCheck( parms, *finding, tics );
		}

		const auto stepped =
			session.AskGame( "game.step", idJson::Object( { { "tics", 1 } } ) );
		if ( !stepped ) {
			return stepped;
		}
	}
}

/*
==============================================================================

    Look and change

==============================================================================
*/

/*
================
Forward

The game knows an operation of this name and answers it
================
*/
template<const char *operation>
static editResult_t<idJson> Forward(
	idEditSession &session, const idEditParms &parms ) {
	return session.AskGame( operation, parms.All() );
}

static constexpr char GAME_STATE[] = "game.state";
static constexpr char GAME_FIND[] = "game.find";
static constexpr char GAME_GET[] = "game.get";
static constexpr char GAME_TRIGGER[] = "game.trigger";
static constexpr char GAME_CALL[] = "game.call";
static constexpr char GAME_COMMAND[] = "game.command";

static idVec3 ToVector( const idJson &json ) {
	idVec3 vector;

	for ( int i = 0; i < 3; i++ ) {
		vector[i] = json.GetArray()[i].GetNumber();
	}
	return vector;
}

/*
================
PlaceToLookAt

The nearest screen of an entity that has some, or its middle
================
*/
static editResult_t<idVec3> PlaceToLookAt(
	idEditSession &session, const idJson &entity, const idVec3 &eye ) {
	const auto target = session.AskGame(
		"game.get", idJson::Object( { { "entity", entity } } ) );
	if ( !target ) {
		return std::unexpected( target.error() );
	}

	if ( const idJson *screens = target->Find( "screens" ) ) {
		std::vector<idVec3> places;
		std::ranges::transform(
			screens->GetArray(), std::back_inserter( places ), ToVector );
		return std::ranges::min( places, {}, [&]( const idVec3 &place ) {
			return ( place - eye ).LengthSqr();
		} );
	}

	const idVec3 min = ToVector( *FindProperty( *target, "bounds.min" ) );
	const idVec3 max = ToVector( *FindProperty( *target, "bounds.max" ) );
	return ( min + max ) * 0.5f;
}

/*
================
FindView

The view that `at` or `toward` asks for
================
*/
static editResult_t<idAngles> FindView(
	idEditSession &session, const idEditParms &parms ) {
	const auto player = session.AskGame(
		"game.get", idJson::Object( { { "entity", "player" } } ) );
	if ( !player ) {
		return std::unexpected( player.error() );
	}
	const idVec3 eye = ToVector( *FindProperty( *player, "player.eye" ) );

	const auto place = parms.Has( "at" )
		? PlaceToLookAt( session, parms.Get( "at" ), eye )
		: parms.GetVector( "toward" );
	return place.transform(
		[&]( const idVec3 &place ) { return ( place - eye ).ToAngles(); } );
}

/*
================
GameInput
================
*/
static editResult_t<idJson> GameInput(
	idEditSession &session, const idEditParms &parms ) {
	for ( const char *name : { "forward", "right", "up" } ) {
		if ( std::fabs( parms.GetNumber( name ) ) > 1.0 ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				std::string( "\"" ) + name + "\" has to be from -1 to 1" );
		}
	}

	if ( parms.Has( "at" ) && parms.Has( "toward" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the player looks either \"at\" an entity or \"toward\" a place" );
	}

	idJson request = parms.All();
	if ( parms.Has( "at" ) || parms.Has( "toward" ) ) {
		const auto angles = FindView( session, parms );
		if ( !angles ) {
			return std::unexpected( angles.error() );
		}
		request.Set( "pitch", idMath::AngleNormalize180( angles->pitch ) );
		request.Set( "yaw", angles->yaw );
	}
	return session.AskGame( "game.input", request );
}

/*
================
GamePicture
================
*/
static editResult_t<idJson> GamePicture(
	idEditSession &session, const idEditParms &parms ) {
	const auto game = session.Game();
	if ( !game ) {
		return std::unexpected( game.error() );
	}
	if ( ( *game )->GetSetup().draw == GAME_DRAWS_NOTHING ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
			.message = "this game draws nothing",
			.hint = "`draw` of `game.start` is \"gl\" or \"webgpu\" for "
					"pictures" } );
	}

	// one after the other, beside the log
	fs::path target;
	if ( parms.Has( "path" ) ) {
		target = fs::absolute( parms.GetPath( "path" ) ).lexically_normal();
	} else {
		target = ( *game )->GetLog().parent_path() / "picture.png";
	}

	auto picture = session.AskGame( "game.picture", idJson::Object() );
	if ( !picture ) {
		return picture;
	}

	std::error_code error;
	const fs::path  source = picture->Find( "file" )->GetUTF8();
	fs::copy_file(
		source, target, fs::copy_options::overwrite_existing, error );
	if ( error ) {
		return EditFail( EDIT_FILE_ERROR,
			"can't write the picture: " + error.message(), target.string() );
	}
	fs::remove( source, error );

	picture->Set( "file", idJson::FromUTF8( target.string() ) );
	return picture;
}

/*
================
Game_StartParms
================
*/
std::vector<editParm_t> Game_StartParms() {
	return {
		{ .name = "map",
			.help = "the map to begin with, `startMap` of the project if "
					"there is none, the menu if it is empty" },
		{ .name = "cvars",
			.help = "cvars of the engine with their values",
			.type = EDIT_KEYS,
			.defaultValue = idJson::Object() },
		{ .name = "draw",
			.help = "what draws the pictures. They need a GPU, but no window",
			.type = EDIT_ENUM,
			.defaultValue = "none",
			.values = { "none", "gl", "webgpu" } },
		{ .name = "width",
			.help = "of the pictures",
			.type = EDIT_INTEGER,
			.defaultValue = 1280 },
		{ .name = "height",
			.help = "of the pictures",
			.type = EDIT_INTEGER,
			.defaultValue = 720 },
		{ .name = "timeout",
			.help = "end the game if an answer takes more seconds, 0 is never",
			.type = EDIT_NUMBER,
			.defaultValue = 120 },
	};
}

/*
================
Game_AddOperations
================
*/
void Game_AddOperations( idEditOperationTable &table ) {
	const editParm_t entityParm = { .name = "entity",
		.help = "the name of an entity, or `player`",
		.required = true,
		.positional = true };

	table.Add( {
		.name = "game.start",
		.help = "Start a game of the project that waits for orders. It is for "
				"`sk4 batch`: the lines that follow play it, and it ends with "
				"the batch. No clock runs in it, 60 tics are a second. The "
				"same lines give the same game.",
		.parms = Game_StartParms(),
		.function = GameStart,
	} );

	table.Add( {
		.name = "game.stop",
		.help = "End the game. It fails if the game can't end in order.",
		.function = GameStop,
	} );

	table.Add( {
		.name = "game.state",
		.help = "Show the map, the tic and the player. The game stands still "
				"if `playing` is false.",
		.function = Forward<GAME_STATE>,
	} );

	table.Add( {
		.name = "game.step",
		.help = "Let the game run for some tics, 60 are a second.",
		.parms = { { .name = "tics",
			.help = "how many",
			.type = EDIT_INTEGER,
			.defaultValue = 1,
			.positional = true } },
		.function = GameStep,
	} );

	table.Add( {
		.name = "game.input",
		.help = "Set what the player holds and where he looks, from the next "
				"tic on. What isn't named is let go, the view stays.",
		.parms = {
			{ .name = "forward",
				.help = "from -1, back, to 1",
				.type = EDIT_NUMBER,
				.defaultValue = 0 },
			{ .name = "right",
				.help = "from -1, left, to 1",
				.type = EDIT_NUMBER,
				.defaultValue = 0 },
			{ .name = "up",
				.help = "jump with 1, crouch with -1",
				.type = EDIT_NUMBER,
				.defaultValue = 0 },
			{ .name = "at",
				.help = "look at the screen of this entity, or at the middle "
						"of one without, once" },
			{ .name = "toward",
				.help = "look at this place, once. With `forward` the player "
						"walks there",
				.type = EDIT_VECTOR },
			{ .name = "yaw",
				.help = "look in this direction, 0 is along x and 90 along y",
				.type = EDIT_NUMBER },
			{ .name = "pitch",
				.help = "look up, below 0, or down, above it",
				.type = EDIT_NUMBER },
			{ .name = "attack",
				.help = "fire, or press what is in front on a screen",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "run",
				.help = "run instead of walking",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "zoom",
				.help = "look through the weapon",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "impulse",
				.help = "press once: 0 to 12 is a weapon, 13 reload, 14 and "
						"15 the next and the last weapon, 19 the PDA",
				.type = EDIT_INTEGER },
		},
		.function = GameInput,
	} );

	table.Add( {
		.name = "game.find",
		.help = "List the entities of the game, those that a script made too. "
				"All filters have to fit.",
		.parms = {
			{ .name = "class",
				.help = "a pattern with * and ? for the entityDef or the class "
						"in C++, like `monster_*` or `idDoor`" },
			{ .name = "name", .help = "a pattern for the name" },
			{ .name = "near",
				.help = "only those whose origin is within `radius` of this "
						"place, the closest first",
				.type = EDIT_VECTOR },
			{ .name = "radius",
				.help = "the distance for `near`",
				.type = EDIT_NUMBER,
				.defaultValue = 256 },
			{ .name = "limit",
				.help = "show only so many, 0 for all. `total` counts them",
				.type = EDIT_INTEGER,
				.defaultValue = 100 },
		},
		.function = Forward<GAME_FIND>,
	} );

	table.Add( {
		.name = "game.get",
		.help = "Show the state of an entity: place, health, what a door, a "
				"light, a mover or the player does, animations, variables of "
				"its script, spawn arguments. `screens` is where its GUIs "
				"are.",
		.parms = { entityParm,
			{ .name = "physics",
				.help = "its bodies too",
				.type = EDIT_BOOL,
				.defaultValue = false } },
		.function = Forward<GAME_GET>,
	} );

	table.Add( {
		.name = "game.trigger",
		.help = "Trigger an entity, as if the player had set it off.",
		.parms = { entityParm },
		.function = Forward<GAME_TRIGGER>,
	} );

	table.Add( {
		.name = "game.call",
		.help = "Call an event of an entity, like `open` of a door or "
				"`getOrigin`. Scripts call the same ones.",
		.parms = {
			entityParm,
			{ .name = "event",
				.help = "its name. The error for a wrong one lists all that "
						"the entity has",
				.required = true,
				.positional = true },
			{ .name = "arguments",
				.help = "numbers, `<x> <y> <z>`, texts and names of entities, "
						"all of them as strings",
				.type = EDIT_LIST,
				.defaultValue = idJson::Array(),
				.positional = true },
		},
		.function = Forward<GAME_CALL>,
	} );

	table.Add( {
		.name = "game.command",
		.help = "Run a command of the console, like `god` or `setviewpos 0 0 "
				"64 90`, and show what it prints.",
		.parms = { { .name = "command",
			.help = "the command with its arguments",
			.required = true,
			.positional = true } },
		.function = Forward<GAME_COMMAND>,
		.text = "output",
	} );

	table.Add( {
		.name = "game.picture",
		.help = "Write what the player sees into a PNG. The game has to be "
				"started with `draw`.",
		.parms = { { .name = "path",
			.help = "the file, in the folder of the game in `.sk4` if there "
					"is none",
			.type = EDIT_PATH,
			.positional = true } },
		.function = GamePicture,
	} );

	table.Add( {
		.name = "game.check",
		.help = "Fail with `check-failed` if a condition doesn't hold. All "
				"that are given have to.",
		.parms = WithConditionParms( {} ),
		.function = GameCheck,
	} );

	table.Add( {
		.name = "game.wait",
		.help = "Let the game run until a condition holds, as `game.check` "
				"takes it. It fails with `check-failed` if that takes too "
				"long.",
		.parms = WithConditionParms( { { .name = "tics",
			.help = "wait no longer than this, 60 are a second",
			.type = EDIT_INTEGER,
			.defaultValue = 600 } } ),
		.function = GameWait,
	} );
}
