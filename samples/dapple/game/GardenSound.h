// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/*
==============================================================================

    What is heard

==============================================================================
*/

enum class gardenSound_t {
	CLICK,
	GRAB,
	HOP,
	DROP,
	NUDGE,
	SAD,
	WIN
};

class idGardenSound {
public:
	void Init( idSoundWorld *world );
	void Shutdown();

	void SetSilent( bool silent );
	void Play( gardenSound_t sound );
	void PlayHappy( int numHappy ); // a note, higher with each
	void Think( int time );

private:
	void PlayShader( const char *name );

	idSoundWorld   *world = nullptr;
	idSoundEmitter *emitter = nullptr;
	bool            hasMusic = false;
};
