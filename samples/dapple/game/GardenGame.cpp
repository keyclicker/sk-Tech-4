// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include <cmath>

#include "GardenGame.h"

static idCVar dapple_open( "dapple_open", "0",
	CVAR_GAME | CVAR_ARCHIVE | CVAR_INTEGER, "the last level that is open" );
static idCVar dapple_silent(
	"dapple_silent", "0", CVAR_GAME | CVAR_ARCHIVE | CVAR_BOOL, "no sound" );
static idCVar dapple_report( "dapple_report", "0", CVAR_GAME | CVAR_BOOL,
	"print the state of the game when it changes, for a program that plays" );

static constexpr float TIC = USERCMD_MSEC * 0.001f; // seconds

static idStr MapName( int level ) {
	return va( "maps/garden_%d.map", level );
}

static idGardenGame &TheGame() {
	return static_cast<idGardenGame &>( *game );
}

static bool HasLevel( int level ) {
	return fileSystem->ReadFile( MapName( level ), nullptr ) > 0;
}

/*
==============================================================================

    Beginning and end

==============================================================================
*/

// "dapplePointer <x> <y> <down>", from 0 to 1. Without any it is the mouse
static void Pointer_f( const idCmdArgs &args ) {
	if ( args.Argc() < 4 ) {
		TheGame().SetPointer( std::nullopt );
		return;
	}
	TheGame().SetPointer( idGardenGame::pointer_t{
		.place = idVec2( atof( args.Argv( 1 ) ), atof( args.Argv( 2 ) ) ),
		.isDown = atoi( args.Argv( 3 ) ) != 0 } );
}

/*
================
idGardenGame::Init
================
*/
void idGardenGame::Init() {
#ifdef GAME_DLL
	// a module has idLib and its cvars for itself
	idLib::Init();
	idCVar::RegisterStaticVars();
#endif

	declManager->RegisterDeclFolder( "def", ".def", DECL_ENTITYDEF );

	const struct {
		const char   *name;
		cmdFunction_t function;
		const char   *help;
	} commands[] = {
		{ "dappleUndo", []( const idCmdArgs & ) { TheGame().Undo(); },
			"take the last step back" },
		{ "dappleRestart", []( const idCmdArgs & ) { TheGame().Restart(); },
			"begin the level again" },
		{ "dappleSound", []( const idCmdArgs & ) { TheGame().ToggleSound(); },
			"turn the sound on or off" },
		{ "dapplePointer", Pointer_f,
			"hold the mouse at a place, for a program that plays" },
	};
	for ( const auto &command : commands ) {
		cmdSystem->AddCommand(
			command.name, command.function, CMD_FL_GAME, command.help );
	}
}

/*
================
idGardenGame::Shutdown
================
*/
void idGardenGame::Shutdown() {
	MapShutdown();
	shown = {};

	cmdSystem->RemoveFlaggedCommands( CMD_FL_GAME );

#ifdef GAME_DLL
	cvarSystem->RemoveFlaggedAutoCompletion( CVAR_GAME );
	idLib::ShutDown();
#endif
}

/*
================
idGardenGame::InitFromNewMap
================
*/
void idGardenGame::InitFromNewMap( const char *mapName,
	idRenderWorld *renderWorld, idSoundWorld *soundWorld, bool, bool, int ) {
	MapShutdown();

	hud.Init();
	sound.Init( soundWorld );
	sound.SetSilent( dapple_silent.GetBool() );
	scene = std::make_unique<idGardenScene>( renderWorld );
	time = 0;
	numTics = 0;

	shown = {};
	while ( HasLevel( shown.numLevels ) ) {
		shown.numLevels++;
	}

	idStr number = mapName;
	number.StripFileExtension();
	number.StripLeadingOnce( "maps/garden_" );
	EnterLevel( atoi( number ) );
}

void idGardenGame::MapShutdown() {
	scene.reset();
	sound.Shutdown();
	garden = {};
}

void idGardenGame::CacheDictionaryMedia( const idDict *dict ) {
	if ( dict && dict->FindKey( "model" ) ) {
		renderModelManager->CheckModel( dict->GetString( "model" ) );
	}
}

/*
================
idGardenGame::EnterLevel
================
*/
void idGardenGame::EnterLevel( int number ) {
	if ( !garden.Load( MapName( number ) ) ) {
		common->Error( "%s is not a garden", MapName( number ).c_str() );
	}
	level = number;

	held = {};
	hovered = {};
	isWon = false;
	solvedFor = 0.0f;
	numHappy = garden.NumHappy();
	hasTouched = false;

	const idDict &settings = garden.Settings();
	shown.level = level;
	shown.numOpen = Min( dapple_open.GetInteger(), shown.numLevels - 1 );
	shown.isTitle = level == 0;
	shown.isEnd = level == shown.numLevels - 1;
	shown.title = settings.GetString( "title" );
	shown.hint = settings.GetString( "hint" );
	shown.praise = "";
	shown.sinceEnter = 0.0f;

	scene->Enter( garden );
	FrameCamera();
	Report();
}

// "begin" is all that our menu says
void idGardenGame::HandleMainMenuCommands(
	const char *command, idUserInterface * ) {
	if ( idStr::Cmp( command, "begin" ) == 0 ) {
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "exec start.cfg\n" );
	}
}

escReply_t idGardenGame::HandleESC( idUserInterface ** ) {
	if ( IsPlaying() && level != 0 ) {
		sound.Play( gardenSound_t::CLICK );
		EnterLevel( 0 );
	}
	return ESC_IGNORE;
}

/*
==============================================================================

    The hand of the player

==============================================================================
*/

void idGardenGame::SetPointer( const std::optional<pointer_t> &pointer ) {
	madeUpPointer = pointer;
}

idGardenGame::pointer_t idGardenGame::ReadPointer(
	const usercmd_t &command ) const {
	if ( madeUpPointer ) {
		return *madeUpPointer;
	}

	// outside of the window it can still let go
	pointer_t pointer = { .place = idVec2( -1.0f, -1.0f ),
		.isDown = ( command.buttons & BUTTON_ATTACK ) != 0 };
	sys->GetMousePosition( pointer.place.x, pointer.place.y );
	return pointer;
}

// 1 is the height of the screen
float idGardenGame::Distance( const idVec2 &a, const idVec2 &b ) const {
	const idVec2 way = b - a;
	return idVec2( way.x * camera.Aspect(), way.y ).Length();
}

idVec2 idGardenGame::PieceOnScreen( int piece ) const {
	const gardenPiece_t &at = garden.Pieces()[piece];
	const idVec3         middle( 0.0f, 0.0f, Max( at.kind->feelHeight, 0.4f ) );

	return camera.Project( ( garden.Place( at.cell ) + middle ) * GARDEN_CELL );
}

/*
================
idGardenGame::TouchAt
================
*/
idGardenGame::touch_t idGardenGame::TouchAt( const idVec2 &pointer ) {
	const gardenButton_t button = hud.ButtonAt( pointer, shown );
	if ( button != gardenButton_t::NONE ) {
		return { .target = target_t::BUTTON,
			.index = hud.LevelAt( pointer, shown ),
			.button = button };
	}
	if ( isWon ) {
		return {};
	}

	const idVec2 sun =
		camera.Project( garden.SunPosition( scene->Sun() ) * GARDEN_CELL );
	if ( Distance( pointer, sun ) < 0.085f ) {
		return { .target = target_t::SUN };
	}

	// the closest one, those that move first
	touch_t touch;
	float   closest = 1.0f;
	for ( size_t i = 0; i < garden.Pieces().size(); i++ ) {
		const int   index = static_cast<int>( i );
		const bool  isMovable = garden.Pieces()[i].kind->isMovable;
		const float distance =
			Distance( pointer, PieceOnScreen( index ) ) / camera.CellHeight();

		if ( distance < ( isMovable ? 0.75f : 0.45f ) && distance < closest ) {
			closest = distance;
			touch = { .target = isMovable ? target_t::PIECE : target_t::PLANT,
				.index = index };
		}
	}
	return touch;
}

/*
================
idGardenGame::SunTimeAt

The point on the path of the sun that is closest on the screen
================
*/
float idGardenGame::SunTimeAt( const idVec2 &pointer ) const {
	constexpr int STEPS = 200;

	float best = 0.0f;
	float bestDistance = idMath::INFINITY;
	for ( int i = 0; i <= STEPS; i++ ) {
		const float part = static_cast<float>( i ) / STEPS;
		const float distance = Distance( pointer,
			camera.Project( garden.SunPosition( part ) * GARDEN_CELL ) );

		if ( distance < bestDistance ) {
			best = part;
			bestDistance = distance;
		}
	}
	return best;
}

void idGardenGame::Press( const touch_t &touch, const idVec2 &pointer ) {
	held = touch;

	switch ( touch.target ) {
		case target_t::SUN:
			grabbedAt =
				pointer - camera.Project( garden.SunPosition() * GARDEN_CELL );
			sound.Play( gardenSound_t::GRAB );
			break;

		case target_t::PIECE:
			grabbedAt = camera.GroundBelow( pointer )
				- garden.Place( garden.Pieces()[touch.index].cell ).ToVec2();
			sound.Play( gardenSound_t::GRAB );
			break;

		case target_t::PLANT:
			scene->Actor( touch.index ).Nudge();
			sound.Play( gardenSound_t::NUDGE );
			break;

		case target_t::BUTTON: PressButton( touch ); break;
		case target_t::NOTHING: break;
	}
}

void idGardenGame::Drag( const idVec2 &pointer ) {
	if ( held.target == target_t::SUN ) {
		garden.SetSun( SunTimeAt( pointer - grabbedAt ) );
	} else if ( held.target == target_t::PIECE ) {
		const gardenCell_t cell = garden.ClosestCell(
			held.index, camera.GroundBelow( pointer ) - grabbedAt );
		const auto way = garden.FindWay( held.index, cell );

		if ( !way.empty() ) {
			garden.Move( held.index, cell );
			scene->Actor( held.index ).Walk( way, garden );
			sound.Play( gardenSound_t::HOP );
		}
	}
}

void idGardenGame::Release() {
	if ( held.target == target_t::SUN || held.target == target_t::PIECE ) {
		hasTouched = true;
		garden.KeepStep();
		sound.Play( gardenSound_t::DROP );
		Report();
	}
	held = {};
}

/*
================
idGardenGame::ThinkPlayer
================
*/
void idGardenGame::ThinkPlayer( const usercmd_t &command ) {
	const pointer_t pointer = ReadPointer( command );
	const bool      isInside = pointer.place.x >= 0.0f;

	if ( held.target == target_t::NOTHING ) {
		hovered = isInside ? TouchAt( pointer.place ) : touch_t();
	}
	if ( pointer.isDown && !wasDown && isInside ) {
		Press( hovered, pointer.place );
	} else if ( pointer.isDown && isInside ) {
		Drag( pointer.place );
	} else if ( !pointer.isDown && wasDown ) {
		Release();
	}
	wasDown = pointer.isDown;

	hud.SetHovered( hovered.button, hovered.index );
}

/*
==============================================================================

    Buttons and keys

==============================================================================
*/

void idGardenGame::PressButton( const touch_t &touch ) {
	switch ( touch.button ) {
		case gardenButton_t::UNDO: Undo(); break;
		case gardenButton_t::RESTART: Restart(); break;
		case gardenButton_t::SOUND: ToggleSound(); break;
		case gardenButton_t::NONE: break;

		case gardenButton_t::LEVEL:
			sound.Play( gardenSound_t::CLICK );
			if ( touch.index != level ) {
				EnterLevel( touch.index );
			}
			break;
	}
}

/*
================
idGardenGame::Undo

The pieces go back the way that they came, as far as there is one
================
*/
void idGardenGame::Undo() {
	const std::vector<gardenPiece_t> before = garden.Pieces();
	if ( !IsPlaying() || isWon || !garden.Undo() ) {
		return;
	}
	ShowSteps( before );
}

void idGardenGame::Restart() {
	const std::vector<gardenPiece_t> before = garden.Pieces();
	if ( !IsPlaying() || isWon || !garden.Restart() ) {
		return;
	}
	ShowSteps( before );
}

void idGardenGame::ShowSteps( const std::vector<gardenPiece_t> &before ) {
	held = {};
	for ( size_t i = 0; i < before.size(); i++ ) {
		const gardenCell_t cell = garden.Pieces()[i].cell;

		if ( cell != before[i].cell ) {
			scene->Actor( static_cast<int>( i ) ).Walk( { cell }, garden );
		}
	}
	sound.Play( gardenSound_t::CLICK );
	Report();
}

void idGardenGame::ToggleSound() {
	dapple_silent.SetBool( !dapple_silent.GetBool() );
	sound.SetSilent( dapple_silent.GetBool() );
	sound.Play( gardenSound_t::CLICK );
}

/*
==============================================================================

    A frame

==============================================================================
*/

/*
================
idGardenGame::ThinkMoods

One more that is happy is a note, higher with each
================
*/
void idGardenGame::ThinkMoods() {
	const int now = garden.NumHappy();

	if ( now > numHappy ) {
		sound.PlayHappy( now );
	} else if ( now < numHappy ) {
		sound.Play( gardenSound_t::SAD );
	}
	numHappy = now;
}

/*
================
idGardenGame::ThinkEnd
================
*/
void idGardenGame::ThinkEnd( float seconds ) {
	if ( shown.isEnd ) {
		// nothing to solve, petals now and then
		if ( numTics % 90 == 30 ) {
			const float across = std::fmod( numTics * 0.0137f, 1.0f );
			hud.Scatter( idVec2( 0.2f + 0.6f * across, 0.35f ), 7 );
		}
		return;
	}

	const bool isHeld =
		held.target == target_t::SUN || held.target == target_t::PIECE;
	const bool isDone = garden.IsSolved() && !isHeld;
	solvedFor = isDone ? solvedFor + seconds : 0.0f;

	if ( !isWon && solvedFor > 0.35f ) {
		Win();
	}
	if ( isWon && solvedFor > 3.1f ) {
		EnterLevel( level + 1 );
	}
}

/*
================
idGardenGame::Win
================
*/
void idGardenGame::Win() {
	static const char *praises[] = { "Good morning!", "Lovely!", "So cozy!",
		"Well done!", "Beautiful!", "Sweet!", "Splendid!", "Wonderful!" };

	isWon = true;
	hovered = {};
	shown.praise = praises[level % std::size( praises )];
	shown.sincePraise = 0.0f;
	dapple_open.SetInteger( Max( dapple_open.GetInteger(), level + 1 ) );
	sound.Play( gardenSound_t::WIN );

	for ( size_t i = 0; i < garden.Pieces().size(); i++ ) {
		const int   index = static_cast<int>( i );
		const float order = static_cast<float>( i );

		scene->Actor( index ).Cheer( 0.12f + order * 0.11f );
		if ( garden.Pieces()[i].kind->wish != gardenWish_t::NONE ) {
			hud.Scatter( PieceOnScreen( index ), 12 );
		}
	}
	Report();
}

// a window can change its shape at any time, and a server has none
void idGardenGame::FrameCamera() {
	const float width = renderSystem->GetScreenWidth();
	const float height = renderSystem->GetScreenHeight();
	const float aspect = width > 0.0f && height > 0.0f ? width / height : 1.6f;

	camera.Frame( garden, aspect );
	hud.Resize( aspect );
}

void idGardenGame::UpdateHud() {
	shown.numOpen = Min( dapple_open.GetInteger(), shown.numLevels - 1 );
	shown.canUndo = garden.CanUndo() && !isWon;
	shown.isSilent = dapple_silent.GetBool();
	shown.sinceEnter += TIC;
	shown.sincePraise += TIC;
}

/*
================
idGardenGame::RunFrame
================
*/
gameReturn_t idGardenGame::RunFrame( const usercmd_t *clientCmds ) {
	time += USERCMD_MSEC;
	numTics++;

	FrameCamera();
	ThinkPlayer( clientCmds[0] );
	ThinkMoods();
	ThinkEnd( TIC );

	scene->Think( garden, camera, ToScene( hovered ), ToScene( held ), TIC );
	hud.Think( TIC );
	sound.Think( time );
	UpdateHud();

	return {};
}

// what the scene has to show as touched
int idGardenGame::ToScene( const touch_t &touch ) {
	switch ( touch.target ) {
		case target_t::SUN: return idGardenScene::THE_SUN;
		case target_t::PIECE: return touch.index;
		default: return idGardenScene::NOTHING;
	}
}

/*
================
idGardenGame::DrawWishes

A bubble over each plant that lacks something. It fades with its mood
================
*/
void idGardenGame::DrawWishes() {
	for ( size_t i = 0; i < garden.Pieces().size(); i++ ) {
		const gardenPiece_t &piece = garden.Pieces()[i];
		const idGardenActor &actor = scene->Actor( static_cast<int>( i ) );
		if ( piece.kind->wish == gardenWish_t::NONE ) {
			continue;
		}

		const float bob = 0.03f * idMath::Sin( time * 0.003f + i * 1.7f );
		const float up = piece.kind->feelHeight + 0.32f + bob;
		const float size = idMath::ClampFloat(
			0.0f, 1.15f, Min( 1.0f - actor.Mood(), actor.Size() ) );

		hud.DrawWish( piece.kind->wish,
			camera.Project(
				( actor.Place() + idVec3( 0.0f, 0.0f, up ) ) * GARDEN_CELL ),
			size );
	}
}

/*
================
idGardenGame::DrawHelp

A level can show what to do first, until the player does something
================
*/
void idGardenGame::DrawHelp() {
	const idDict &settings = garden.Settings();
	const idStr   shows = settings.GetString( "shows" );
	const float   since = shown.sinceEnter - 2.0f;

	if ( shows.IsEmpty() || hasTouched || since < 0.0f
		|| held.target != target_t::NOTHING ) {
		return;
	}

	if ( shows == "sun" ) {
		const float to = garden.Sun() + settings.GetFloat( "shows_way" );

		hud.DrawHand( camera.Project( garden.SunPosition() * GARDEN_CELL ),
			camera.Project( garden.SunPosition( to ) * GARDEN_CELL ), since );
		return;
	}

	for ( size_t i = 0; i < garden.Pieces().size(); i++ ) {
		if ( garden.Pieces()[i].name == shows ) {
			const idVec2 to = settings.GetVec2( "shows_way" );
			const idVec2 from = PieceOnScreen( static_cast<int>( i ) );
			const idVec3 place = garden.Place( garden.Pieces()[i].cell );
			const idVec2 way =
				camera.Project(
					( place + idVec3( to.x, to.y, 0.0f ) ) * GARDEN_CELL )
				- camera.Project( place * GARDEN_CELL );

			hud.DrawHand( from, from + way, since );
		}
	}
}

bool idGardenGame::Draw( int ) {
	if ( !IsPlaying() ) {
		return false;
	}

	scene->Draw( camera, time );
	DrawWishes();
	DrawHelp();
	hud.DrawPetals();
	hud.Draw( shown );
	return true;
}

void idGardenGame::Report() const {
	if ( dapple_report.GetBool() ) {
		common->Printf( "dapple %s\n", State().Write().c_str() );
	}
}
