// SPDX-License-Identifier: GPL-3.0-or-later

#include "../idlib/precompiled.h"

#include "RemoteControl.h"

idRemoteControl remoteControl;

static idCVar com_remote( "com_remote", "0",
	CVAR_BOOL | CVAR_SYSTEM | CVAR_INIT,
	"obey the program that started this one, through a pipe between the two. "
	"Without orders the game stands still" );

// where a picture waits for whoever asked for it
static const char *PICTURE_FILE = "remote.png";

/*
================
Fail

Codes are those of the editing API, which passes them on
================
*/
static std::unexpected<idJson> Fail(
	const char *code, std::string_view message, const char *hint = "" ) {
	idJson error = idJson::Object( {
		{ "code", code },
		{ "message", message },
	} );

	if ( hint[0] ) {
		error.Set( "hint", hint );
	}
	return std::unexpected( std::move( error ) );
}

/*
==============================================================================

    Parameters

    sk4 has checked them, others may not. One of another type throws.

==============================================================================
*/

static double NumberParm(
	const idJson &parms, const char *name, double otherwise ) {
	const idJson *value = parms.Find( name );

	return value ? value->GetNumber() : otherwise;
}

static bool BoolParm( const idJson &parms, const char *name ) {
	const idJson *value = parms.Find( name );

	return value && value->GetBool();
}

/*
================
idRemoteControl::Init
================
*/
void idRemoteControl::Init() {
	if ( !com_remote.GetBool() ) {
		return;
	}

	channel = idSysChannel::ToParent();
	if ( !channel ) {
		common->FatalError(
			"com_remote is set, but no program is at the other end" );
	}
	com_fixedStep.SetBool( true );
}

/*
================
idRemoteControl::WaitForFrame
================
*/
void idRemoteControl::WaitForFrame() {
	if ( !channel ) {
		return;
	}
	if ( isStarting ) {
		isStarting = false;
		return;
	}
	if ( isStepping && ContinueStep() ) {
		return;
	}

	std::string line;
	while ( !isStepping ) {
		if ( channel->Receive( line ) != CHANNEL_LINE ) {
			// nobody is left to play for
			channel.reset();
			cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
			return;
		}
		HandleLine( line );
	}
}

/*
================
idRemoteControl::ContinueStep

False if it is over, by an error or as all its tics ran
================
*/
bool idRemoteControl::ContinueStep() {
	if ( error.empty() && framesLeft > 0 ) {
		framesLeft--;
		return true;
	}

	isStepping = false;
	Answer( State() );
	return false;
}

/*
================
idRemoteControl::Answer

An error that the engine reported meanwhile is the answer, whatever came out
================
*/
void idRemoteControl::Answer( const result_t &result ) {
	const result_t given =
		error.empty() ? result : Fail( "game-failed", error );

	idJson answer = idJson::Object( { { "ok", given.has_value() } } );
	if ( given ) {
		answer.Set( "result", *given );
	} else {
		answer.Set( "error", given.error() );
	}

	idJson list = idJson::Array();
	for ( const std::string &warning : warnings ) {
		list.Append( idJson::Object( { { "message", warning } } ) );
	}
	answer.Set( "warnings", std::move( list ) );

	warnings.clear();
	error.clear();

	// the next request finds out if nobody reads it
	channel->Send( answer.Write() );
}

/*
================
idRemoteControl::HandleLine
================
*/
void idRemoteControl::HandleLine( const std::string &line ) {
	const auto request = idJson::Parse( line );
	if ( !request ) {
		Answer( Fail( "bad-json", request.error().message ) );
		return;
	}

	const auto run = [&]() -> result_t {
		const idJson *operation =
			request->IsObject() ? request->Find( "operation" ) : nullptr;
		if ( !operation || !operation->IsString() ) {
			return Fail(
				"invalid-parameter", "a request has an \"operation\"" );
		}

		const idJson *parms = request->Find( "parameters" );
		try {
			return Handle(
				operation->GetUTF8(), parms ? *parms : idJson::Object() );
		} catch ( const idException & ) {
			// NoteError has it
			return Fail( "game-failed", "the engine reported an error" );
		} catch ( const std::bad_variant_access & ) {
			return Fail(
				"invalid-parameter", "a parameter is of the wrong type" );
		}
	};
	const result_t result = run();

	isCapturing = false;
	if ( !isStepping ) {
		Answer( result );
	}
}

/*
================
idRemoteControl::Handle

What isn't about the engine is up to the game
================
*/
idRemoteControl::result_t idRemoteControl::Handle(
	const std::string &operation, const idJson &parms ) {
	if ( operation == "game.state" ) {
		return State();
	}
	if ( operation == "game.step" ) {
		framesLeft = Max( 1, (int)NumberParm( parms, "tics", 1 ) ) - 1;
		isStepping = true;
		return idJson();
	}
	if ( operation == "game.command" ) {
		return Command( parms );
	}
	if ( operation == "game.input" ) {
		return Input( parms );
	}
	if ( operation == "game.picture" ) {
		return Picture( parms );
	}

	idStr answer;
	gameEdit->HandleRequest( operation.c_str(), parms.Write().c_str(), answer );

	const idJson json = idJson::Parse( answer.c_str() ).value();
	if ( const idJson *failure = json.Find( "error" ) ) {
		return std::unexpected( *failure );
	}
	return *json.Find( "result" );
}

/*
================
idRemoteControl::State
================
*/
idRemoteControl::result_t idRemoteControl::State() {
	idStr answer;
	gameEdit->HandleRequest( "game.state", "{}", answer );

	// a menu stops the game
	idJson state = *idJson::Parse( answer.c_str() ).value().Find( "result" );
	state.Set( "playing", session->IsPlaying() );
	return state;
}

/*
================
idRemoteControl::Command

A `wait` in it leaves the rest to the next steps
================
*/
idRemoteControl::result_t idRemoteControl::Command( const idJson &parms ) {
	const idJson *command = parms.Find( "command" );
	if ( !command ) {
		return Fail( "invalid-parameter", "\"command\" is missing" );
	}

	output.clear();
	isCapturing = true;
	cmdSystem->BufferCommandText(
		CMD_EXEC_APPEND, ( command->GetText().value_or( "" ) + "\n" ).c_str() );
	cmdSystem->ExecuteCommandBuffer();

	return idJson::Object( { { "output", output } } );
}

/*
================
idRemoteControl::Input

What the player holds from now on. The view stays where it is if the request
says nothing about it
================
*/
idRemoteControl::result_t idRemoteControl::Input( const idJson &parms ) {
	if ( !session->IsPlaying() || !gameEdit->PlayerIsValid() ) {
		return Fail( "not-found", "there is no player to move" );
	}

	const auto move = [&]( const char *name ) {
		const float part = NumberParm( parms, name, 0.0 );
		return idMath::ClampChar( idMath::Ftoi( part * 127.0f ) );
	};

	usercmdInput_t input;
	input.forwardmove = move( "forward" );
	input.rightmove = move( "right" );
	input.upmove = move( "up" );
	input.buttons = ( BoolParm( parms, "attack" ) ? BUTTON_ATTACK : 0 )
		| ( BoolParm( parms, "run" ) ? BUTTON_RUN : 0 )
		| ( BoolParm( parms, "zoom" ) ? BUTTON_ZOOM : 0 );
	input.impulse = (int)NumberParm( parms, "impulse", -1 );

	// a player turns by the difference between the view and the command
	idAngles view;
	idAngles delta;
	gameEdit->PlayerGetViewAngles( view );
	gameEdit->PlayerGetDeltaViewAngles( delta );
	view.pitch = NumberParm( parms, "pitch", view.pitch );
	view.yaw = NumberParm( parms, "yaw", view.yaw );
	input.angles = view - delta;

	usercmdGen->HoldInput( input );
	return State();
}

/*
================
idRemoteControl::Picture
================
*/
idRemoteControl::result_t idRemoteControl::Picture( const idJson & ) {
	fileSystem->RemoveFile( PICTURE_FILE );

	const int width = renderSystem->GetScreenWidth();
	const int height = renderSystem->GetScreenHeight();

	// the console is not a part of the game
	console->Close();
	console->ClearNotifyLines();
	renderSystem->TakeScreenshot( width, height, PICTURE_FILE, 1, nullptr );

	return idJson::Object( {
		{ "file",
			idJson::FromUTF8( fileSystem->RelativePathToOSPath(
				PICTURE_FILE, "fs_savepath" ) ) },
		{ "width", width },
		{ "height", height },
	} );
}

/*
==============================================================================

    What the engine says

==============================================================================
*/

void idRemoteControl::NotePrint( const char *text ) {
	if ( channel && isCapturing ) {
		output += text;
	}
}

void idRemoteControl::NoteWarning( const char *text ) {
	if ( channel && !std::ranges::contains( warnings, text ) ) {
		warnings.emplace_back( text );
	}
}

// the first one is the reason for the others
void idRemoteControl::NoteError( const char *text ) {
	if ( channel && error.empty() ) {
		error = text;
	}
}
