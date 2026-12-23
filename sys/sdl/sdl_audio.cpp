#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../../sound/snd_local.h"

#include <SDL3/SDL.h>

/*
==============================================================================

    Audio device.

    The mixer adds a block of MIXBUFFER_SAMPLES every 93 msec of the system
    clock. The device plays them at its own rate, from another thread. A
    cushion of sound in between hides that the tic is late now and then, and a
    slight change of speed keeps it at its size when the clocks drift apart.

==============================================================================
*/

class idAudioHardwareSDL : public idAudioHardware {
public:
	~idAudioHardwareSDL( void );

	virtual bool Initialize( void );
	virtual void Write( void );

	virtual int GetNumberOfSpeakers( void ) { return numSpeakers; }
	virtual short *GetMixBuffer( void ) { return mixBuffer; }

private:
	static const int MAX_SPEAKERS = 6;
	static const int CUSHION_SAMPLES = MIXBUFFER_SAMPLES / 2;

	SDL_AudioStream *stream = NULL;
	int              numSpeakers = 2;
	short            mixBuffer[MIXBUFFER_SAMPLES * MAX_SPEAKERS];

	int BytesFor( int samples ) const {
		return samples * numSpeakers * sizeof( short );
	}
};

/*
================
idAudioHardware::Alloc
================
*/
idAudioHardware *idAudioHardware::Alloc( void ) {
	return new idAudioHardwareSDL;
}

/*
================
idAudioHardwareSDL::~idAudioHardwareSDL
================
*/
idAudioHardwareSDL::~idAudioHardwareSDL( void ) {
	if ( stream ) {
		// closes the device as well
		SDL_DestroyAudioStream( stream );
		SDL_QuitSubSystem( SDL_INIT_AUDIO );
	}
}

/*
================
idAudioHardwareSDL::Initialize
================
*/
bool idAudioHardwareSDL::Initialize( void ) {
	common->Printf( "------ SDL sound initialization ------\n" );

	if ( !SDL_InitSubSystem( SDL_INIT_AUDIO ) ) {
		common->Printf( "no sound: %s\n", SDL_GetError() );
		return false;
	}

	// mix 5.1 only for a device that has it
	SDL_AudioSpec device = {};
	SDL_GetAudioDeviceFormat(
		SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &device, NULL );
	if ( idSoundSystemLocal::s_numberOfSpeakers.GetInteger() >= 6
		&& device.channels >= 6 ) {
		numSpeakers = 6;
	}

	const SDL_AudioSpec mix = { SDL_AUDIO_S16, numSpeakers, PRIMARYFREQ };

	stream = SDL_OpenAudioDeviceStream(
		SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &mix, NULL, NULL );
	if ( !stream ) {
		common->Printf( "no sound: %s\n", SDL_GetError() );
		SDL_QuitSubSystem( SDL_INIT_AUDIO );
		return false;
	}
	SDL_ResumeAudioStreamDevice( stream );

	common->Printf(
		"%s audio, %d speakers\n", SDL_GetCurrentAudioDriver(), numSpeakers );
	common->Printf( "--------------------------------------\n" );
	return true;
}

/*
================
idAudioHardwareSDL::Write

called by the async thread
================
*/
void idAudioHardwareSDL::Write( void ) {
	int queued = SDL_GetAudioStreamQueued( stream );

	// the device was asleep: what it hasn't played is too old
	if ( queued > BytesFor( CUSHION_SAMPLES + 2 * MIXBUFFER_SAMPLES ) ) {
		SDL_ClearAudioStream( stream );
		queued = 0;
	}

	// at the start, or after the engine was busy for too long
	if ( queued == 0 ) {
		static const short silence[CUSHION_SAMPLES * MAX_SPEAKERS] = {};

		queued = BytesFor( CUSHION_SAMPLES );
		SDL_PutAudioStreamData( stream, silence, queued );
	}

	// +-0.5% at most, which nobody hears. Tics jitter, so leave small errors
	const float error = float( queued - BytesFor( CUSHION_SAMPLES ) )
		/ BytesFor( CUSHION_SAMPLES );
	const float correction = idMath::Fabs( error ) > 0.5f
		? idMath::ClampFloat( -1.0f, 1.0f, error )
		: 0.0f;
	SDL_SetAudioStreamFrequencyRatio( stream, 1.0f + 0.005f * correction );

	SDL_PutAudioStreamData( stream, mixBuffer, BytesFor( MIXBUFFER_SAMPLES ) );
}
