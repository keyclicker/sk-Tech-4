// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenSound.h"

void idGardenSound::Init( idSoundWorld *soundWorld ) {
	world = soundWorld;
	emitter = world ? world->AllocSoundEmitter() : nullptr;
	hasMusic = false;
}

void idGardenSound::Shutdown() {
	if ( emitter ) {
		emitter->Free( true );
	}
	emitter = nullptr;
	world = nullptr;
}

void idGardenSound::SetSilent( bool silent ) {
	constexpr float SILENCE = -60.0f; // in decibels

	if ( world ) {
		world->FadeSoundClasses( 0, silent ? SILENCE : 0.0f, 0.3f );
	}
}

void idGardenSound::PlayShader( const char *name ) {
	if ( emitter ) {
		emitter->StartSound( declManager->FindSound( name ), SCHANNEL_ANY );
	}
}

void idGardenSound::Play( gardenSound_t sound ) {
	switch ( sound ) {
		case gardenSound_t::CLICK: PlayShader( "dapple/click" ); break;
		case gardenSound_t::GRAB: PlayShader( "dapple/grab" ); break;
		case gardenSound_t::HOP: PlayShader( "dapple/hop" ); break;
		case gardenSound_t::DROP: PlayShader( "dapple/drop" ); break;
		case gardenSound_t::NUDGE: PlayShader( "dapple/nudge" ); break;
		case gardenSound_t::SAD: PlayShader( "dapple/sad" ); break;
		case gardenSound_t::WIN: PlayShader( "dapple/win" ); break;
	}
}

void idGardenSound::PlayHappy( int numHappy ) {
	constexpr int NUM_NOTES = 6;

	PlayShader( va( "dapple/happy%d", Min( numHappy, NUM_NOTES ) ) );
}

/*
================
idGardenSound::Think

All sounds are global, but a world without a listener is silent
================
*/
void idGardenSound::Think( int time ) {
	if ( !world ) {
		return;
	}
	world->PlaceListener( vec3_origin, mat3_identity, 1, time, "" );

	if ( !hasMusic ) {
		PlayShader( "dapple/music" );
		hasMusic = true;
	}
}
