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

#pragma once

#include <atomic>
#include <memory>
#include <span>
#include <vector>

// demo sound commands
enum soundDemoCommand_t {
	SCMD_STATE, // followed by a load game state
	SCMD_PLACE_LISTENER,
	SCMD_ALLOC_EMITTER,

	SCMD_FREE,
	SCMD_UPDATE,
	SCMD_START,
	SCMD_MODIFY,
	SCMD_STOP,
	SCMD_FADE
};

const int SOUND_MAX_CHANNELS = 8;

// four seconds
const int SOUND_DECODER_FREE_DELAY = 1000 * MIXBUFFER_SAMPLES / USERCMD_MSEC;

const int PRIMARYFREQ = 44100; // samples per second

// if volume is below this, it will always multiply to zero
const float SND_EPSILON = 1.0f / 32768.0f;

class idSoundCache;
class idSoundSample;
class idSoundWorldLocal;

/*
==============================================================================

    Threads

    The main thread starts, changes and stops sounds. The async thread mixes
    a block of them every 93 msec. It holds the first critical section of the
    system for the whole tic, so the main thread takes the same one around
    everything the mixer must not see half done.

==============================================================================
*/

// The critical sections are not recursive: never call something that locks
class idSoundLock {
public:
	explicit idSoundLock( int index = CRITICAL_SECTION_ZERO ) : index( index ) {
		Sys_EnterCriticalSection( index );
	}
	~idSoundLock() { Sys_LeaveCriticalSection( index ); }

	idSoundLock( const idSoundLock & ) = delete;
	idSoundLock &operator=( const idSoundLock & ) = delete;

private:
	int index;
};

/*
==============================================================================

    What is in a sound file

==============================================================================
*/

enum soundFormat_t {
	SOUND_FORMAT_PCM,
	SOUND_FORMAT_OGG // decoded while it plays
};

struct waveFormat_t {
	soundFormat_t format = SOUND_FORMAT_PCM;
	int           nChannels = 0;
	int           nSamplesPerSec = 0;
	int           wBitsPerSample = 0;
};

// one of the two, as the format says
struct soundData_t {
	std::vector<short> samples; // of all channels, interleaved
	std::vector<byte>  encoded; // a whole .ogg file

	int Size() const {
		return samples.size() * sizeof( short ) + encoded.size();
	}
};

// A decoder keeps what it plays, even if the cache drops the sample
using soundDataPtr_t = std::shared_ptr<const soundData_t>;

/*
==============================================================================

idWaveFile

    Reads a whole .wav or .ogg file. The file can be anything, so nothing in
    it is trusted.

==============================================================================
*/

class idWaveFile {
public:
	// an .ogg is preferred to the .wav of that name, which is all the shaders
	// know. False if there is neither, or it is not a sound
	bool Load( const char *fileName );

	const waveFormat_t &GetFormat() const { return format; }

	// of all channels together
	int GetNumSamples() const { return numSamples; }

	soundDataPtr_t TakeData() {
		return std::make_shared<const soundData_t>( std::move( data ) );
	}

	// the file that Load reads
	static idStr FindFile( const char *fileName );

private:
	waveFormat_t format;
	int          numSamples = 0;
	soundData_t  data;

	bool ParseWave( std::span<const byte> file );
	bool ParseOgg( std::vector<byte> file );
};

/*
==============================================================================

idAudioHardware

    The output device. The sound system fills its mix buffer and writes that,
    one block after the other. Each platform has its own.

==============================================================================
*/

class idAudioHardware {
public:
	static idAudioHardware *Alloc();

	virtual ~idAudioHardware() = default;

	virtual bool Initialize() = 0;

	// play what is in the mix buffer after everything written before it
	virtual void Write() = 0;

	virtual int GetNumberOfSpeakers() = 0;

	// MIXBUFFER_SAMPLES 16-bit samples per speaker, interleaved
	virtual short *GetMixBuffer() = 0;
};

/*
==============================================================================

  This class holds the actual wavefile bitmap, size, and info.

==============================================================================
*/

class idSoundSample {
public:
	idStr name; // name of the sample file

	// the most recent of all images used in creation, for reloadImages command
	ID_TIME_T timestamp = 0;

	waveFormat_t   objectInfo;
	int            objectSize = 0; // in samples of all channels
	int            objectMemSize = 0;
	soundDataPtr_t data; // NULL when purged

	bool defaultSound = false;
	bool purged = true;

	// so we can tell which samples aren't needed any more
	bool levelLoadReferenced = false;

	// how often a sample is halved from 44kHz
	int DownSampleShift() const;
	int LengthIn44kHzSamples() const;

	ID_TIME_T GetNewTimeStamp() const;
	void Load(); // loads the current sound based on name

	// reloads if timestamp has changed, or always if force
	void Reload( bool force );
	void PurgeSoundSample(); // frees all data

private:
	void MakeDefault(); // turns it into a beep
	void SetData( const waveFormat_t &format, int numSamples,
		soundDataPtr_t newData, bool isDefault );
};

/*
==============================================================================

  Sound sample decoder.

  One for each channel that plays. It remembers where it is in an .ogg file
  and goes on from there. Used by both threads: lights flicker with the
  sound that is heard.

==============================================================================
*/

struct stb_vorbis;

class idSampleDecoder {
public:
	idSampleDecoder() = default;
	~idSampleDecoder();

	idSampleDecoder( const idSampleDecoder & ) = delete;
	idSampleDecoder &operator=( const idSampleDecoder & ) = delete;

	// writes sampleCount44k samples, silence where there are none
	void Decode( const idSoundSample *sample, int sampleOffset44k,
		int sampleCount44k, float *dest );
	void ClearDecoder();

	const idSoundSample *GetSample() const { return lastSample; }
	int GetLastDecodeTime() const { return lastDecodeTime; }

private:
	bool                 failed = false; // stays silent
	const idSoundSample *lastSample = nullptr;
	soundDataPtr_t       lastData; // what ogg reads from
	int                  lastSampleOffset = 0;
	std::atomic<int>     lastDecodeTime = 0;
	stb_vorbis          *ogg = nullptr;

	void Clear();
	int DecodePCM( const idSoundSample *sample, int sampleOffset,
		int sampleCount, float *dest );
	int DecodeOGG( const idSoundSample *sample, int sampleOffset,
		int sampleCount, float *dest );
};

/*
==============================================================================

idSoundEmitterLocal

==============================================================================
*/

enum removeStatus_t {
	REMOVE_STATUS_INVALID = -1,
	REMOVE_STATUS_ALIVE = 0,
	REMOVE_STATUS_WAITSAMPLEFINISHED = 1,
	REMOVE_STATUS_SAMPLEFINISHED = 2
};

// A volume on its way to another one, in dB and in samples of 44 kHz.
class idSoundFade {
public:
	int   fadeStart44kHz;
	int   fadeEnd44kHz;
	float fadeStartVolume; // in dB
	float fadeEndVolume;   // in dB

	void Clear();
	float FadeDbAt44kHz( int current44kHz ) const;
};

/*
==============================================================================

    Effects. They keep the end of a block for the next one.

==============================================================================
*/

// lets through what is below a frequency
class SoundFX_Lowpass {
public:
	void Clear() { *this = {}; }
	void SetParms( float frequency, float resonance );
	void Process( float *samples, int numSamples );

private:
	float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
	float b1 = 0.0f, b2 = 0.0f;

	// the last two samples, before and after
	float in1 = 0.0f, in2 = 0.0f;
	float out1 = 0.0f, out2 = 0.0f;
};

// an echo that gets quieter every time
class SoundFX_Comb {
public:
	void Process( float *samples, int numSamples, int delay, float feedback );

private:
	static constexpr int MAX_DELAY = 50000;

	std::vector<float> buffer; // the last MAX_DELAY samples at most
	int                current = 0;
};

// what the enviro suit does to one speaker
struct enviroSuitFX_t {
	SoundFX_Lowpass lowpass;
	SoundFX_Comb    combs[2];
};

// A position between two samples: a whole one and a fraction of it.
class FracTime {
public:
	int   time = 0;
	float frac = 0.0f;

	void Set( int val ) {
		time = val;
		frac = 0;
	};
	void Increment( float val ) {
		frac += val;
		while ( frac >= 1.f ) {
			time++;
			frac--;
		}
	};
};

class idSoundChannel;

// plays a channel slower than it was recorded, for the hell time of d3xp
class idSlowChannel {
public:
	void Reset() { *this = {}; }

	void GatherChannelSamples( const idSoundChannel &chan, float speed,
		int sampleOffset44k, int sampleCount44k, float *dest );

	bool IsActive() const { return active; }

	// in samples of 22 kHz
	FracTime GetCurrentPosition() const { return curPosition; }

private:
	bool            active = false;
	FracTime        curPosition;
	int             curSampleOffset = -10000;
	SoundFX_Lowpass lowpass;
};

// One sound that an emitter plays. A slot in the emitter: it is in use while
// triggerState is set. The mixer reads it in another thread.
class idSoundChannel {
public:
	idSoundChannel();

	void Clear();
	void Start();
	void Stop();
	void GatherChannelSamples(
		int sampleOffset44k, int sampleCount44k, float *dest ) const;

	bool triggerState;
	int  trigger44kHzTime;     // hardware time sample the channel started
	int  triggerGame44kHzTime; // game time sample time the channel started

	// combines the shader parms and the per-channel overrides
	soundShaderParms_t parms;

	idSoundSample       *leadinSample; // if not looped, this is the only sample
	s_channelType        triggerChannel;
	const idSoundShader *soundShader;
	std::unique_ptr<idSampleDecoder> decoder; // while it plays
	float                            diversity;
	float lastVolume; // last calculated volume based on distance

	// last calculated volume for each speaker, so we can smoothly fade
	float       lastV[6];
	idSoundFade channelFade;
	bool        disallowSlow;
};

// A place that sounds come from, with a slot for each sound it plays at a time.
// The sound world owns it and uses it again: after Free the pointer is not to
// be touched, it may belong to somebody else.
class idSoundEmitterLocal : public idSoundEmitter {
public:
	idSoundEmitterLocal();

	//----------------------------------------------

	// the "time" parameters should be game time in msec, which is used to make
	// queries return deterministic values regardless of async buffer scheduling

	// a non-immediate free will let all currently playing sounds complete
	void Free( bool immediate ) override;

	// the parms specified will be the default overrides for all sounds started
	// on this emitter. NULL is acceptable for parms
	void UpdateEmitter( const idVec3 &origin, int listenerId,
		const soundShaderParms_t *parms ) override;

	// returns the length of the started sound in msec
	int StartSound( const idSoundShader *shader, const s_channelType channel,
		float diversity = 0, int shaderFlags = 0,
		bool allowSlow = true /* D3XP */ ) override;

	// can pass SCHANNEL_ANY
	void ModifySound(
		const s_channelType channel, const soundShaderParms_t *parms ) override;
	void StopSound( const s_channelType channel ) override;
	void FadeSound(
		const s_channelType channel, float to, float over ) override;

	bool CurrentlyPlaying() const override;

	// can pass SCHANNEL_ANY
	float CurrentAmplitude() override;

	// used for save games
	int Index() const override;

	//----------------------------------------------

	void Clear();

	void OverrideParms( const soundShaderParms_t *base,
		const soundShaderParms_t *over, soundShaderParms_t *out );
	void CheckForCompletion( int current44kHzTime );
	void Spatialize( idVec3 listenerPos, int listenerArea, idRenderWorld *rw );

	idSoundWorldLocal *soundWorld; // the world that holds this emitter

	int            index; // in world emitter list
	removeStatus_t removeStatus;

	idVec3             origin;
	int                listenerId;
	soundShaderParms_t parms; // default overrides for all channels

	// the following are calculated in UpdateEmitter, and don't need to be
	// archived
	float maxDistance; // greatest of all playing channel distances

	// so an emitter that slides out of the world continues playing
	int  lastValidPortalArea;
	bool playing; // if false, no channel is active
	bool hasShakes;

	// the virtual sound origin, either the real sound origin,
	// or a point through a portal chain
	idVec3 spatializedOrigin;

	// in meters
	float realDistance;

	// in meters, this may be the straight-line distance, or
	// it may go through a chain of portals.  If there
	// is not an open-portal path, distance will be > maxDistance
	float distance;

	// a single soundEmitter can have many channels playing from the same point
	idSoundChannel channels[SOUND_MAX_CHANNELS];

	idSlowChannel slowChannels[SOUND_MAX_CHANNELS];

	// where a channel is heard from, and how far that is in meters: through the
	// portals, or straight if the sound doesn't care about them
	const idVec3 &ChannelOrigin( const idSoundChannel *chan ) const;
	float ChannelDistance( const idSoundChannel *chan ) const;

	idSlowChannel &GetSlowChannel( const idSoundChannel *chan ) {
		return slowChannels[chan - channels];
	}

	// this is just used for feedback to the game or rendering system:
	// flashing lights and screen shakes.  Because the material expression
	// evaluation doesn't do common subexpression removal, we cache the
	// last generated value
	int   ampTime;
	float amplitude;
};

/*
==============================================================================

idSoundWorldLocal

==============================================================================
*/

// The areas a sound came through on its way to the listener, as a list on the
// stack.
struct soundPortalTrace_t {
	int                       portalArea;
	const soundPortalTrace_t *prevStack;
};

// The emitters of one world and the listener. The game calls it from the main
// thread, while the mixer reads it in the thread of the sound.
class idSoundWorldLocal : public idSoundWorld {
public:
	~idSoundWorldLocal() override;

	// call at each map start
	void ClearAllSoundEmitters() override;
	void StopAllSounds() override;

	// get a new emitter that can play sounds in this world
	idSoundEmitter *AllocSoundEmitter() override;

	// for load games
	idSoundEmitter *EmitterForIndex( int index ) override;

	// query data from all emitters in the world
	float CurrentShakeAmplitudeForPosition(
		const int time, const idVec3 &listererPosition ) override;

	// where is the camera/microphone
	// listenerId allows listener-private sounds to be added
	void PlaceListener( const idVec3 &origin, const idMat3 &axis,
		const int listenerId, const int gameTime,
		const idStr &areaName ) override;

	// fade all sounds in the world with a given shader soundClass
	// to is in Db (sigh), over is in seconds
	void FadeSoundClasses(
		const int soundClass, const float to, const float over ) override;

	// dumps the current state and begins archiving commands
	void StartWritingDemo( idDemoFile *demo ) override;
	void StopWritingDemo() override;

	// read a sound command from a demo file
	void ProcessDemoCommand( idDemoFile *readDemo ) override;

	// background music
	void PlayShaderDirectly( const char *name, int channel = -1 ) override;

	// pause and unpause the sound world
	void Pause() override;
	void UnPause() override;
	bool IsPaused() override;

	// avidump
	void AVIOpen( const char *path, const char *name ) override;
	void AVIClose() override;

	// SaveGame Support
	void WriteToSaveGame( idFile *savefile ) override;
	void ReadFromSaveGame( idFile *savefile ) override;

	static void ReadFromSaveGameSoundChannel(
		idFile *saveGame, idSoundChannel *ch );
	static void WriteToSaveGameSoundChannel(
		idFile *saveGame, const idSoundChannel *ch );

	// demos have them too
	static void ReadSoundShaderParms( idFile *file, soundShaderParms_t *parms );
	static void WriteSoundShaderParms(
		idFile *file, const soundShaderParms_t *parms );

	void SetSlowmo( bool active ) override;
	void SetSlowmoSpeed( float speed ) override;
	void SetEnviroSuit( bool active ) override;

	//=======================================

	idSoundWorldLocal();

	void Shutdown();
	void Init( idRenderWorld *rw );

	// update
	void ForegroundUpdate( int currentTime );
	void UpdateEmitters( int currentTime );
	void DrawEmitter( const idSoundEmitterLocal *def ) const;
	void OffsetSoundTime( int offset44kHz );

	idSoundEmitterLocal *AllocLocalSoundEmitter();
	idSoundEmitterLocal *EmitterFromDemo( idDemoFile *readDemo );

	// the steps of AddChannelContribution
	float ChannelVolume( const idSoundEmitterLocal *sound,
		const idSoundChannel *chan, int current44kHz ) const;
	void SpeakerVolumes( const idSoundEmitterLocal *sound,
		const idSoundChannel *chan, int numSpeakers, float volume,
		float ears[6] ) const;
	void CalcEars( int numSpeakers, const idVec3 &origin, float spatialize,
		float ears[6] ) const;
	void AddChannelContribution( idSoundEmitterLocal *sound,
		idSoundChannel *chan, int current44kHz, int numSpeakers,
		float *finalMixBuffer );
	void MixLoop( int current44kHz, int numSpeakers, float *finalMixBuffer );
	void AVIUpdate();
	void AVIWriteWave();
	void ResolveOrigin( const int stackDepth,
		const soundPortalTrace_t *prevStack, const int soundArea,
		const float dist, const idVec3 &soundOrigin, idSoundEmitterLocal *def );
	float FindAmplitude( idSoundEmitterLocal *sound, const int localTime,
		const idVec3 *listenerPosition, const s_channelType channel,
		bool shakesOnly );

	//============================================

	idRenderWorld *rw;        // for portals and debug drawing
	idDemoFile    *writeDemo; // if not NULL, archive commands here

	idMat3 listenerAxis;
	idVec3 listenerPos; // position in meters
	int    listenerPrivateId;
	idVec3 listenerQU; // position in "quake units"
	int    listenerArea;
	idStr  listenerAreaName;
	int    listenerEnvironmentID;

	int gameMsec;
	int game44kHz;
	int pause44kHz;
	int lastAVI44kHz; // determine when we need to mix and write another block

	idList<idSoundEmitterLocal *> emitters;

	idSoundFade soundClassFade[SOUND_MAX_CLASSES]; // for global sound fading

	// avi stuff
	idFile *fpa[6];
	idStr   aviDemoPath;
	idStr   aviDemoName;

	idSoundEmitterLocal *localSound; // just for playShaderDirectly()

	bool  slowmoActive;
	float slowmoSpeed;
	bool  enviroSuitActive;
};

/*
==============================================================================

  The actual sound cache.

  A sample stays until the program ends, sound shaders point to it. Only what
  is in it is purged when no level needs it.

==============================================================================
*/

class idSoundCache {
public:
	idSoundSample *FindSound( const idStr &fname );

	const std::vector<std::unique_ptr<idSoundSample>> &GetSamples() const {
		return samples;
	}

	void ReloadSounds( bool force );

	void BeginLevelLoad();
	void EndLevelLoad();

	void PrintMemInfo( MemInfo_t *mi );

private:
	std::vector<std::unique_ptr<idSoundSample>> samples;
	idHashIndex                                 hash; // by name
};

/*
==============================================================================

idSoundSystemLocal

==============================================================================
*/

// Implements idSoundSystem. There is one, soundSystemLocal.
class idSoundSystemLocal : public idSoundSystem {
public:
	idSoundSystemLocal() { isInitialized = false; }

	// all non-hardware initialization
	void Init() override;

	// shutdown routine
	void Shutdown() override;

	// sound is attached to the window, and must be recreated when the window is
	// changed
	bool ShutdownHW() override;
	bool InitHW() override;

	// async loop, called at 60Hz
	int AsyncUpdate( int time ) override;

	void SetMute( bool mute ) override;

	cinData_t ImageForTime(
		const int milliseconds, const bool waveform ) override;

	int GetSoundDecoderInfo(
		int index, soundDecoderInfo_t &decoderInfo ) override;

	// if rw == NULL, no portal occlusion or rendered debugging is available
	idSoundWorld *AllocSoundWorld( idRenderWorld *rw ) override;

	// specifying NULL will cause silence to be played
	void SetPlayingSoundWorld( idSoundWorld *soundWorld ) override;

	// some tools, like the sound dialog, may be used in both the game and the
	// editor This can return NULL, so check!
	idSoundWorld *GetPlayingSoundWorld() override;

	void BeginLevelLoad() override;
	void EndLevelLoad( const char *mapString ) override;

	void PrintMemInfo( MemInfo_t *mi ) override;

	//-------------------------

	int GetCurrent44kHzTime() const;
	float dB2Scale( const float val ) const;
	int NumSpeakers() const;
	int SamplesToMilliseconds( int samples ) const;
	int MillisecondsToSamples( int ms ) const;

	void DoEnviroSuit( float *samples, int numSamples, int numSpeakers );

	// NULL without a device
	std::unique_ptr<idAudioHardware> snd_audio_hw;

	// NULL with s_noSound
	std::unique_ptr<idSoundCache> soundCache;

	idSoundWorldLocal *currentSoundWorld; // the one to mix each async tic

	// set by the async thread, the clock of all the sounds
	std::atomic<int> CurrentSoundTime;

	// the block of the clock that is mixed next, -1 before the first one
	int nextWriteBlock;

	alignas( 16 ) float finalMixBuffer[6 * MIXBUFFER_SAMPLES];

	bool              isInitialized;
	std::atomic<bool> muted;

	int meterTops[256];
	int meterTopsTime[256];

	std::vector<dword> graph; // the image of the level meter

	float volumesDB[1200]; // dB to float volume conversion

	enviroSuitFX_t enviroSuitFX[6]; // for each speaker

	static idCVar s_noSound;
	static idCVar s_quadraticFalloff;
	static idCVar s_drawSounds;
	static idCVar s_minVolume6;
	static idCVar s_dotbias6;
	static idCVar s_minVolume2;
	static idCVar s_dotbias2;
	static idCVar s_spatializationDecay;
	static idCVar s_showStartSound;
	static idCVar s_maxSoundsPerShader;
	static idCVar s_reverse;
	static idCVar s_showLevelMeter;
	static idCVar s_meterTopTime;
	static idCVar s_volume;
	static idCVar s_constantAmplitude;
	static idCVar s_playDefaultSound;
	static idCVar s_useOcclusion;
	static idCVar s_subFraction;
	static idCVar s_globalFraction;
	static idCVar s_doorDistanceAdd;
	static idCVar s_singleEmitter;
	static idCVar s_numberOfSpeakers;
	static idCVar s_force22kHz;
	static idCVar s_clipVolumes;
	static idCVar s_realTimeDecoding;

	static idCVar s_slowAttenuate;

	static idCVar s_enviroSuitCutoffFreq;
	static idCVar s_enviroSuitCutoffQ;

	static idCVar s_reverbTime;
	static idCVar s_reverbFeedback;
	static idCVar s_enviroSuitVolumeScale;
	static idCVar s_skipHelltimeFX;
};

extern idSoundSystemLocal soundSystemLocal;
