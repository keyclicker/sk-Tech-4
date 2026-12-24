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

#include "../idlib/precompiled.h"

#include "snd_local.h"

#ifdef ID_DEDICATED
idCVar idSoundSystemLocal::s_noSound(
	"s_noSound", "1", CVAR_SOUND | CVAR_BOOL | CVAR_ROM, "" );
#else
idCVar idSoundSystemLocal::s_noSound(
	"s_noSound", "0", CVAR_SOUND | CVAR_BOOL | CVAR_NOCHEAT, "" );
#endif
idCVar idSoundSystemLocal::s_quadraticFalloff(
	"s_quadraticFalloff", "1", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_drawSounds( "s_drawSounds", "0",
	CVAR_SOUND | CVAR_INTEGER, "", 0, 2,
	idCmdSystem::ArgCompletion_Integer<0, 2> );
idCVar idSoundSystemLocal::s_showStartSound(
	"s_showStartSound", "0", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_useOcclusion(
	"s_useOcclusion", "1", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_maxSoundsPerShader( "s_maxSoundsPerShader", "0",
	CVAR_SOUND | CVAR_ARCHIVE, "", 0, 10,
	idCmdSystem::ArgCompletion_Integer<0, 10> );
idCVar idSoundSystemLocal::s_showLevelMeter(
	"s_showLevelMeter", "0", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_constantAmplitude(
	"s_constantAmplitude", "-1", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_minVolume6(
	"s_minVolume6", "0", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_dotbias6(
	"s_dotbias6", "0.8", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_minVolume2(
	"s_minVolume2", "0.25", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_dotbias2(
	"s_dotbias2", "1.1", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_spatializationDecay(
	"s_spatializationDecay", "2", CVAR_SOUND | CVAR_ARCHIVE | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_reverse(
	"s_reverse", "0", CVAR_SOUND | CVAR_ARCHIVE | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_meterTopTime(
	"s_meterTopTime", "2000", CVAR_SOUND | CVAR_ARCHIVE | CVAR_INTEGER, "" );
idCVar idSoundSystemLocal::s_volume( "s_volume_dB", "0",
	CVAR_SOUND | CVAR_ARCHIVE | CVAR_FLOAT, "volume in dB" );
idCVar idSoundSystemLocal::s_playDefaultSound( "s_playDefaultSound", "1",
	CVAR_SOUND | CVAR_ARCHIVE | CVAR_BOOL, "play a beep for missing sounds" );
idCVar idSoundSystemLocal::s_subFraction( "s_subFraction", "0.75",
	CVAR_SOUND | CVAR_ARCHIVE | CVAR_FLOAT, "volume to subwoofer in 5.1" );
idCVar idSoundSystemLocal::s_globalFraction( "s_globalFraction", "0.8",
	CVAR_SOUND | CVAR_ARCHIVE | CVAR_FLOAT,
	"volume to all speakers when not spatialized" );
idCVar idSoundSystemLocal::s_doorDistanceAdd( "s_doorDistanceAdd", "150",
	CVAR_SOUND | CVAR_ARCHIVE | CVAR_FLOAT,
	"reduce sound volume with this distance when going through a door" );
idCVar idSoundSystemLocal::s_singleEmitter( "s_singleEmitter", "0",
	CVAR_SOUND | CVAR_INTEGER, "mute all sounds but this emitter" );
idCVar idSoundSystemLocal::s_numberOfSpeakers( "s_numberOfSpeakers", "2",
	CVAR_SOUND | CVAR_ARCHIVE, "number of speakers" );
idCVar idSoundSystemLocal::s_force22kHz(
	"s_force22kHz", "0", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_clipVolumes(
	"s_clipVolumes", "1", CVAR_SOUND | CVAR_BOOL, "" );
idCVar idSoundSystemLocal::s_realTimeDecoding(
	"s_realTimeDecoding", "1", CVAR_SOUND | CVAR_BOOL | CVAR_INIT, "" );

idCVar idSoundSystemLocal::s_slowAttenuate( "s_slowAttenuate", "1",
	CVAR_SOUND | CVAR_BOOL, "slowmo sounds attenuate over shorted distance" );
idCVar idSoundSystemLocal::s_enviroSuitCutoffFreq(
	"s_enviroSuitCutoffFreq", "2000", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_enviroSuitCutoffQ(
	"s_enviroSuitCutoffQ", "2", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_reverbTime(
	"s_reverbTime", "1000", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_reverbFeedback(
	"s_reverbFeedback", "0.333", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_enviroSuitVolumeScale(
	"s_enviroSuitVolumeScale", "0.9", CVAR_SOUND | CVAR_FLOAT, "" );
idCVar idSoundSystemLocal::s_skipHelltimeFX(
	"s_skipHelltimeFX", "0", CVAR_SOUND | CVAR_BOOL, "" );

idSoundSystemLocal soundSystemLocal;
idSoundSystem     *soundSystem = &soundSystemLocal;

/*
===============
SoundReloadSounds_f

  this is called from the main thread
===============
*/
void SoundReloadSounds_f( const idCmdArgs &args ) {
	if ( !soundSystemLocal.soundCache ) {
		return;
	}
	bool force = false;
	if ( args.Argc() == 2 ) {
		force = true;
	}
	soundSystem->SetMute( true );
	soundSystemLocal.soundCache->ReloadSounds( force );
	soundSystem->SetMute( false );
	common->Printf( "sound: changed sounds reloaded\n" );
}

/*
===============
ListSounds_f

Optional parameter to only list sounds containing that string
===============
*/
void ListSounds_f( const idCmdArgs &args ) {
	const char *snd = args.Argv( 1 );

	if ( !soundSystemLocal.soundCache ) {
		common->Printf( "No sound.\n" );
		return;
	}

	int totalSounds = 0;
	int totalSamples = 0;
	int totalMemory = 0;
	for ( const auto &sample : soundSystemLocal.soundCache->GetSamples() ) {
		if ( snd && sample->name.Find( snd, false ) < 0 ) {
			continue;
		}

		const waveFormat_t &info = sample->objectInfo;

		const char *stereo = ( info.nChannels == 2 ? "ST" : "  " );
		const char *format =
			( info.format == SOUND_FORMAT_OGG ) ? "OGG" : "WAV";
		const char *defaulted = ( sample->defaultSound ? "(DEFAULTED)"
				: sample->purged                       ? "(PURGED)"
													   : "" );

		common->Printf( "%s %dkHz %6dms %5dkB %4s %s%s\n", stereo,
			sample->objectInfo.nSamplesPerSec / 1000,
			soundSystemLocal.SamplesToMilliseconds(
				sample->LengthIn44kHzSamples() ),
			sample->objectMemSize >> 10, format, sample->name.c_str(),
			defaulted );

		if ( !sample->purged ) {
			totalSamples += sample->objectSize;
			totalMemory += sample->objectMemSize;
		}
		totalSounds++;
	}
	common->Printf( "%8d total sounds\n", totalSounds );
	common->Printf( "%8d total samples loaded\n", totalSamples );
	common->Printf( "%8d kB total system memory used\n", totalMemory >> 10 );
}

/*
===============
ListSoundDecoders_f
===============
*/
void ListSoundDecoders_f( const idCmdArgs &args ) {
	int                      i, j, numActiveDecoders, numWaitingDecoders;
	const idSoundWorldLocal *sw = soundSystemLocal.currentSoundWorld;

	if ( !sw ) {
		common->Printf( "No sound world is playing.\n" );
		return;
	}

	numActiveDecoders = numWaitingDecoders = 0;

	for ( i = 0; i < sw->emitters.Num(); i++ ) {
		idSoundEmitterLocal *sound = sw->emitters[i];

		if ( !sound ) {
			continue;
		}

		// run through all the channels
		for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &sound->channels[j];

			if ( chan->decoder == nullptr ) {
				continue;
			}

			const idSoundSample *sample = chan->decoder->GetSample();

			if ( sample != nullptr ) {
				continue;
			}

			const char *format =
				( chan->leadinSample->objectInfo.format == SOUND_FORMAT_OGG )
				? "OGG"
				: "WAV";
			common->Printf( "%3d waiting %s: %s\n", numWaitingDecoders, format,
				chan->leadinSample->name.c_str() );

			numWaitingDecoders++;
		}
	}

	for ( i = 0; i < sw->emitters.Num(); i++ ) {
		idSoundEmitterLocal *sound = sw->emitters[i];

		if ( !sound ) {
			continue;
		}

		// run through all the channels
		for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &sound->channels[j];

			if ( chan->decoder == nullptr ) {
				continue;
			}

			const idSoundSample *sample = chan->decoder->GetSample();

			if ( sample == nullptr ) {
				continue;
			}

			const char *format =
				( sample->objectInfo.format == SOUND_FORMAT_OGG ) ? "OGG"
																  : "WAV";

			int localTime =
				soundSystemLocal.GetCurrent44kHzTime() - chan->trigger44kHzTime;
			int sampleTime =
				sample->LengthIn44kHzSamples() * sample->objectInfo.nChannels;
			int percent;
			if ( sampleTime <= 0 ) {
				percent = 100;
			} else if ( localTime > sampleTime ) {
				if ( chan->parms.soundShaderFlags & SSF_LOOPING ) {
					percent = ( localTime % sampleTime ) * 100 / sampleTime;
				} else {
					percent = 100;
				}
			} else {
				percent = localTime * 100 / sampleTime;
			}

			common->Printf( "%3d decoding %3d%% %s: %s\n", numActiveDecoders,
				percent, format, sample->name.c_str() );

			numActiveDecoders++;
		}
	}

	common->Printf( "%d decoders\n", numWaitingDecoders + numActiveDecoders );
	common->Printf( "%d waiting decoders\n", numWaitingDecoders );
	common->Printf( "%d active decoders\n", numActiveDecoders );
}

/*
===============
TestSound_f

  this is called from the main thread
===============
*/
void TestSound_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		common->Printf( "Usage: testSound <file>\n" );
		return;
	}
	if ( soundSystemLocal.currentSoundWorld ) {
		soundSystemLocal.currentSoundWorld->PlayShaderDirectly(
			args.Argv( 1 ) );
	}
}

/*
===============
SoundSystemRestart_f

restart the sound thread

  this is called from the main thread
===============
*/
void SoundSystemRestart_f( const idCmdArgs &args ) {
	soundSystem->SetMute( true );
	soundSystemLocal.ShutdownHW();
	soundSystemLocal.InitHW();
	soundSystem->SetMute( false );
}

/*
===============
idSoundSystemLocal::Init

initialize the sound system
===============
*/
void idSoundSystemLocal::Init() {
	common->Printf( "----- Initializing Sound System ------\n" );

	isInitialized = false;
	muted = false;

	currentSoundWorld = nullptr;
	soundCache = nullptr;

	CurrentSoundTime = 0;

	nextWriteBlock = -1;

	memset( meterTops, 0, sizeof( meterTops ) );
	memset( meterTopsTime, 0, sizeof( meterTopsTime ) );

	for ( int i = -600; i < 600; i++ ) {
		float pt = i * 0.1f;
		volumesDB[i + 600] = pow( 2.0f, ( pt * ( 1.0f / 6.0f ) ) );
	}

	if ( !s_noSound.GetBool() ) {
		soundCache = std::make_unique<idSoundCache>();
	}

	cmdSystem->AddCommand(
		"listSounds", ListSounds_f, CMD_FL_SOUND, "lists all sounds" );
	cmdSystem->AddCommand( "listSoundDecoders", ListSoundDecoders_f,
		CMD_FL_SOUND, "list active sound decoders" );
	cmdSystem->AddCommand( "reloadSounds", SoundReloadSounds_f,
		CMD_FL_SOUND | CMD_FL_CHEAT, "reloads all sounds" );
	cmdSystem->AddCommand( "testSound", TestSound_f,
		CMD_FL_SOUND | CMD_FL_CHEAT, "tests a sound",
		idCmdSystem::ArgCompletion_SoundName );
	cmdSystem->AddCommand( "s_restart", SoundSystemRestart_f, CMD_FL_SOUND,
		"restarts the sound system" );

	common->Printf( "sound system initialized.\n" );
	common->Printf( "--------------------------------------\n" );
}

/*
===============
idSoundSystemLocal::Shutdown
===============
*/
void idSoundSystemLocal::Shutdown() {
	ShutdownHW();

	// destroy all the sounds
	soundCache = nullptr;
}

/*
===============
idSoundSystemLocal::InitHW
===============
*/
bool idSoundSystemLocal::InitHW() {
	// without a cache the sound shaders have nothing to play
	if ( s_noSound.GetBool() || !soundCache ) {
		return false;
	}

	ShutdownHW();

	auto hardware =
		std::unique_ptr<idAudioHardware>( idAudioHardware::Alloc() );
	if ( !hardware || !hardware->Initialize()
		|| hardware->GetNumberOfSpeakers() == 0 ) {
		return false;
	}

	// put the real number in there
	s_numberOfSpeakers.SetInteger( hardware->GetNumberOfSpeakers() );

	// the mixer runs from here on
	const idSoundLock lock;
	snd_audio_hw = std::move( hardware );
	isInitialized = true;

	return true;
}

/*
===============
idSoundSystemLocal::ShutdownHW
===============
*/
bool idSoundSystemLocal::ShutdownHW() {
	if ( !isInitialized ) {
		return false;
	}

	common->Printf( "Shutting down sound hardware\n" );

	// take it away from the mixer, then close it
	std::unique_ptr<idAudioHardware> hardware;
	{
		const idSoundLock lock;
		hardware = std::move( snd_audio_hw );
		isInitialized = false;
	}

	return true;
}

/*
===============
idSoundSystemLocal::GetCurrent44kHzTime
===============
*/
int idSoundSystemLocal::GetCurrent44kHzTime() const {
	if ( snd_audio_hw ) {
		return CurrentSoundTime;
	}

	// nothing is mixed, but sounds still take their time
	return int( int64_t( Sys_Milliseconds() ) * PRIMARYFREQ / 1000 );
}

/*
===================
idSoundSystemLocal::NumSpeakers

how many the mixer mixes for, also without a device
===================
*/
int idSoundSystemLocal::NumSpeakers() const {
	return snd_audio_hw ? snd_audio_hw->GetNumberOfSpeakers() : 2;
}

/*
===================
idSoundSystemLocal::AsyncUpdate

all the scheduling is based on time, a block of MIXBUFFER_SAMPLES at a time
the audio device follows, see idAudioHardware::Write

the caller is in the critical section that idSoundLock takes
===================
*/
int idSoundSystemLocal::AsyncUpdate( int inTime ) {
	if ( !isInitialized ) {
		return 0;
	}

	const int currentBlock =
		int( int64_t( inTime ) * PRIMARYFREQ / 1000 / MIXBUFFER_SAMPLES );

	if ( nextWriteBlock == -1 ) {
		nextWriteBlock = currentBlock;
	}

	if ( currentBlock < nextWriteBlock ) {
		return 0;
	}

	if ( nextWriteBlock != currentBlock ) {
		Sys_Printf(
			"missed %d sound updates\n", currentBlock - nextWriteBlock );
	}

	int sampleTime = currentBlock * MIXBUFFER_SAMPLES;
	int numSpeakers = snd_audio_hw->GetNumberOfSpeakers();

	// clear the buffer for all the mixing output
	SIMDProcessor->Memset(
		finalMixBuffer, 0, MIXBUFFER_SAMPLES * sizeof( float ) * numSpeakers );

	// let the active sound world mix all the channels in unless muted or avi
	// demo recording
	if ( !muted && currentSoundWorld && !currentSoundWorld->fpa[0] ) {
		currentSoundWorld->MixLoop( sampleTime, numSpeakers, finalMixBuffer );
	}

	short *dest = snd_audio_hw->GetMixBuffer();

	SIMDProcessor->MixedSoundToSamples(
		dest, finalMixBuffer, MIXBUFFER_SAMPLES * numSpeakers );

	// allow swapping the left / right speaker channels for people with miswired
	// systems
	if ( numSpeakers == 2 && s_reverse.GetBool() ) {
		for ( int j = 0; j < MIXBUFFER_SAMPLES; j++ ) {
			std::swap( dest[j * 2], dest[j * 2 + 1] );
		}
	}
	snd_audio_hw->Write();

	nextWriteBlock = currentBlock + 1;
	CurrentSoundTime = sampleTime;

	return Sys_Milliseconds() - inTime;
}

/*
===================
idSoundSystemLocal::dB2Scale
===================
*/
float idSoundSystemLocal::dB2Scale( const float val ) const {
	if ( val == 0.0f ) {
		return 1.0f; // most common
	} else if ( val <= -60.0f ) {
		return 0.0f;
	} else if ( val >= 60.0f ) {
		return powf( 2.0f, val * ( 1.0f / 6.0f ) );
	}
	int ival = (int)( ( val + 60.0f ) * 10.0f );
	return volumesDB[ival];
}

/*
===================
idSoundSystemLocal::ImageForTime
===================
*/
cinData_t idSoundSystemLocal::ImageForTime(
	const int milliseconds, const bool waveform ) {
	cinData_t ret = {};
	int       i, j;

	if ( !isInitialized ) {
		return ret;
	}

	const idSoundLock lock;

	graph.assign( 256 * 128, 0 );
	const float *accum =
		finalMixBuffer; // unfortunately, these are already clamped
	int time = eventLoop->Milliseconds();

	int numSpeakers = snd_audio_hw->GetNumberOfSpeakers();

	if ( !waveform ) {
		for ( j = 0; j < numSpeakers; j++ ) {
			int meter = 0;
			for ( i = 0; i < MIXBUFFER_SAMPLES; i++ ) {
				float result = idMath::Fabs( accum[i * numSpeakers + j] );
				if ( result > meter ) {
					meter = result;
				}
			}

			meter /= 256; // 32768 becomes 128
			if ( meter > 128 ) {
				meter = 128;
			}
			int offset;
			int xsize;
			if ( numSpeakers == 6 ) {
				offset = j * 40;
				xsize = 20;
			} else {
				offset = j * 128;
				xsize = 63;
			}
			int   x, y;
			dword color = 0xff00ff00;
			for ( y = 0; y < 128; y++ ) {
				for ( x = 0; x < xsize; x++ ) {
					graph[( 127 - y ) * 256 + offset + x] = color;
				}
				if ( y > meter ) {
					break;
				}
			}

			if ( meter > meterTops[j] ) {
				meterTops[j] = meter;
				meterTopsTime[j] = time + s_meterTopTime.GetInteger();
			} else if ( time > meterTopsTime[j] && meterTops[j] > 0 ) {
				meterTops[j]--;
				if ( meterTops[j] ) {
					meterTops[j]--;
				}
			}
		}

		for ( j = 0; j < numSpeakers; j++ ) {
			int meter = meterTops[j];

			int offset;
			int xsize;
			if ( numSpeakers == 6 ) {
				offset = j * 40;
				xsize = 20;
			} else {
				offset = j * 128;
				xsize = 63;
			}
			int   x, y;
			dword color;
			if ( meter <= 80 ) {
				color = 0xff007f00;
			} else if ( meter <= 112 ) {
				color = 0xff007f7f;
			} else {
				color = 0xff00007f;
			}
			for ( y = meter; y < 128 && y < meter + 4; y++ ) {
				for ( x = 0; x < xsize; x++ ) {
					graph[( 127 - y ) * 256 + offset + x] = color;
				}
			}
		}
	} else {
		dword colors[] = {
			0xff007f00,
			0xff007f7f,
			0xff00007f,
			0xff00ff00,
			0xff00ffff,
			0xff0000ff,
		};

		for ( j = 0; j < numSpeakers; j++ ) {
			int   xx = 0;
			float fmeter;
			int   step = MIXBUFFER_SAMPLES / 256;
			for ( i = 0; i < MIXBUFFER_SAMPLES; i += step ) {
				fmeter = 0.0f;
				for ( int x = 0; x < step; x++ ) {
					float result = accum[( i + x ) * numSpeakers + j];
					result = result / 32768.0f;
					fmeter += result;
				}
				fmeter /= 4.0f;
				if ( fmeter < -1.0f ) {
					fmeter = -1.0f;
				} else if ( fmeter > 1.0f ) {
					fmeter = 1.0f;
				}
				int meter = ( fmeter * 63.0f );
				graph[( meter + 64 ) * 256 + xx] = colors[j];

				if ( meter < 0 ) {
					meter = -meter;
				}
				if ( meter > meterTops[xx] ) {
					meterTops[xx] = meter;
					meterTopsTime[xx] = time + 100;
				} else if ( time > meterTopsTime[xx] && meterTops[xx] > 0 ) {
					meterTops[xx]--;
					if ( meterTops[xx] ) {
						meterTops[xx]--;
					}
				}
				xx++;
			}
		}
		for ( i = 0; i < 256; i++ ) {
			int meter = meterTops[i];
			for ( int y = -meter; y < meter; y++ ) {
				graph[( y + 64 ) * 256 + i] = colors[numSpeakers % 6];
			}
		}
	}
	ret.imageHeight = 128;
	ret.imageWidth = 256;
	ret.image = reinterpret_cast<const byte *>( graph.data() );

	return ret;
}

/*
===================
idSoundSystemLocal::GetSoundDecoderInfo
===================
*/
int idSoundSystemLocal::GetSoundDecoderInfo(
	int index, soundDecoderInfo_t &decoderInfo ) {
	int                      i, j, firstEmitter, firstChannel;
	const idSoundWorldLocal *sw = soundSystemLocal.currentSoundWorld;

	if ( !sw ) {
		return -1;
	}

	if ( index < 0 ) {
		firstEmitter = 0;
		firstChannel = 0;
	} else {
		firstEmitter = index / SOUND_MAX_CHANNELS;
		firstChannel = index - firstEmitter * SOUND_MAX_CHANNELS + 1;
	}

	for ( i = firstEmitter; i < sw->emitters.Num(); i++ ) {
		idSoundEmitterLocal *sound = sw->emitters[i];

		if ( !sound ) {
			continue;
		}

		// run through all the channels
		for ( j = firstChannel; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &sound->channels[j];

			if ( chan->decoder == nullptr ) {
				continue;
			}

			const idSoundSample *sample = chan->decoder->GetSample();

			if ( sample == nullptr ) {
				continue;
			}

			decoderInfo.name = sample->name;
			decoderInfo.format =
				( sample->objectInfo.format == SOUND_FORMAT_OGG ) ? "OGG"
																  : "WAV";
			decoderInfo.numChannels = sample->objectInfo.nChannels;
			decoderInfo.numSamplesPerSecond = sample->objectInfo.nSamplesPerSec;
			decoderInfo.num44kHzSamples = sample->LengthIn44kHzSamples();
			decoderInfo.numBytes = sample->objectMemSize;
			decoderInfo.looping =
				( chan->parms.soundShaderFlags & SSF_LOOPING ) != 0;
			decoderInfo.lastVolume = chan->lastVolume;
			decoderInfo.start44kHzTime = chan->trigger44kHzTime;
			decoderInfo.current44kHzTime =
				soundSystemLocal.GetCurrent44kHzTime();

			return ( i * SOUND_MAX_CHANNELS + j );
		}

		firstChannel = 0;
	}
	return -1;
}

/*
===================
idSoundSystemLocal::AllocSoundWorld
===================
*/
idSoundWorld *idSoundSystemLocal::AllocSoundWorld( idRenderWorld *rw ) {
	idSoundWorldLocal *local = new idSoundWorldLocal;

	local->Init( rw );

	return local;
}

/*
===================
idSoundSystemLocal::SetMute
===================
*/
void idSoundSystemLocal::SetMute( bool muteOn ) {
	muted = muteOn;
}

/*
===================
idSoundSystemLocal::SamplesToMilliseconds
===================
*/
int idSoundSystemLocal::SamplesToMilliseconds( int samples ) const {
	return ( samples / ( PRIMARYFREQ / 1000 ) );
}

/*
===================
idSoundSystemLocal::SamplesToMilliseconds
===================
*/
int idSoundSystemLocal::MillisecondsToSamples( int ms ) const {
	return ( ms * ( PRIMARYFREQ / 1000 ) );
}

/*
===================
idSoundSystemLocal::SetPlayingSoundWorld

specifying NULL will cause silence to be played
===================
*/
void idSoundSystemLocal::SetPlayingSoundWorld( idSoundWorld *soundWorld ) {
	const idSoundLock lock;
	currentSoundWorld = static_cast<idSoundWorldLocal *>( soundWorld );
}

/*
===================
idSoundSystemLocal::GetPlayingSoundWorld
===================
*/
idSoundWorld *idSoundSystemLocal::GetPlayingSoundWorld() {
	return currentSoundWorld;
}

/*
===================
idSoundSystemLocal::BeginLevelLoad
===================
*/

void idSoundSystemLocal::BeginLevelLoad() {
	if ( !isInitialized ) {
		return;
	}
	soundCache->BeginLevelLoad();
}

/*
===================
idSoundSystemLocal::EndLevelLoad
===================
*/
void idSoundSystemLocal::EndLevelLoad( const char *mapstring ) {
	if ( !isInitialized ) {
		return;
	}
	soundCache->EndLevelLoad();
}

/*
============================================================
SoundFX and misc effects
============================================================
*/

/*
===================
SoundFX_Lowpass::SetParms

A Butterworth filter of the second order, more resonance is less of a peak
===================
*/
void SoundFX_Lowpass::SetParms( float frequency, float resonance ) {
	frequency = Max( frequency, 1.0f );
	const float c = 1.0f / idMath::Tan( idMath::PI * frequency / PRIMARYFREQ );

	a1 = 1.0f / ( 1.0f + resonance * c + c * c );
	a2 = 2.0f * a1;
	a3 = a1;
	b1 = 2.0f * ( 1.0f - c * c ) * a1;
	b2 = ( 1.0f - resonance * c + c * c ) * a1;
}

/*
===================
SoundFX_Lowpass::Process
===================
*/
void SoundFX_Lowpass::Process( float *samples, int numSamples ) {
	for ( int i = 0; i < numSamples; i++ ) {
		const float in = samples[i];
		const float out = a1 * in + a2 * in1 + a3 * in2 - b1 * out1 - b2 * out2;

		in2 = in1;
		in1 = in;
		out2 = out1;
		out1 = out;
		samples[i] = out;
	}
}

/*
===================
SoundFX_Comb::Process
===================
*/
void SoundFX_Comb::Process(
	float *samples, int numSamples, int delay, float feedback ) {
	buffer.resize( MAX_DELAY );
	delay = idMath::ClampInt( 1, MAX_DELAY, delay );

	for ( int i = 0; i < numSamples; i++ ) {
		if ( current >= delay ) {
			current = 0;
		}

		const float out = buffer[current];
		buffer[current] = out * feedback + samples[i];
		samples[i] = out;
		current++;
	}
}

/*
===================
idSoundSystemLocal::DoEnviroSuit

each effect is quieter by s_enviroSuitVolumeScale
===================
*/
void idSoundSystemLocal::DoEnviroSuit(
	float *samples, int numSamples, int numSpeakers ) {
	const float volume = s_enviroSuitVolumeScale.GetFloat();
	const float feedback = s_reverbFeedback.GetFloat();

	for ( int i = 0; i < numSpeakers; i++ ) {
		enviroSuitFX_t &fx = enviroSuitFX[i];

		// what this speaker plays
		float      speaker[MIXBUFFER_SAMPLES];
		const auto scale = [&] {
			for ( int j = 0; j < numSamples; j++ ) {
				speaker[j] *= volume;
			}
		};
		assert( numSamples <= MIXBUFFER_SAMPLES );
		for ( int j = 0; j < numSamples; j++ ) {
			speaker[j] = samples[j * numSpeakers + i];
		}

		scale();
		fx.lowpass.SetParms(
			s_enviroSuitCutoffFreq.GetFloat(), s_enviroSuitCutoffQ.GetFloat() );
		fx.lowpass.Process( speaker, numSamples );

		// two echoes, a bit different for every speaker
		for ( int k = 0; k < 2; k++ ) {
			const int delay = int( s_reverbTime.GetFloat() ) + i * 100 + k * 5;

			scale();
			fx.combs[k].Process( speaker, numSamples, delay, feedback );
		}

		for ( int j = 0; j < numSamples; j++ ) {
			samples[j * numSpeakers + i] = speaker[j];
		}
	}
}

/*
=================
idSoundSystemLocal::PrintMemInfo
=================
*/
void idSoundSystemLocal::PrintMemInfo( MemInfo_t *mi ) {
	if ( soundCache ) {
		soundCache->PrintMemInfo( mi );
	}
}
