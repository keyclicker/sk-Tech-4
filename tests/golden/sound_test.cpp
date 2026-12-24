#include <string>
#include <vector>

#include "../../idlib/precompiled.h"

#include "../../sound/snd_local.h"

#include "Golden.h"

/*
==============================================================================

    Sound files, their cache and the mixer. Nothing is heard: a test mixes a
    block by itself and looks at the samples.

==============================================================================
*/

/*
================
Little

A number as a .wav has it
================
*/
template<typename T>
static std::string Little( T value ) {
	std::string bytes;

	for ( size_t i = 0; i < sizeof( T ); i++ ) {
		bytes += char( value >> ( 8 * i ) );
	}
	return bytes;
}

static std::string Chunk( const char *name, const std::string &content ) {
	return name + Little<uint32_t>( content.size() ) + content;
}

/*
================
WaveHeader
================
*/
static std::string WaveHeader( int rate = 22050 ) {
	return "WAVE"
		+ Chunk( "fmt ",
			Little<short>( 1 ) + Little<short>( 1 ) + Little<int>( rate )
				+ Little<int>( rate * 2 ) + Little<short>( 2 )
				+ Little<short>( 16 ) );
}

/*
================
Load
================
*/
static bool Load( const std::string &file, idWaveFile &wave ) {
	fileSystem->WriteFile( "sound/test/new.wav", file.data(), file.size() );

	wave = {};
	return wave.Load( "sound/test/new.wav" );
}

TEST( sound, waveFiles ) {
	idWaveFile        wave;
	const std::string samples = Little<short>( 5 ) + Little<short>( -7 );

	CHECK( Load(
		Chunk( "RIFF", WaveHeader() + Chunk( "data", samples ) ), wave ) );
	CHECK_EQ( wave.GetFormat().nSamplesPerSec, 22050 );
	CHECK_EQ( wave.GetFormat().nChannels, 1 );
	CHECK_EQ( wave.GetNumSamples(), 2 );
	CHECK_EQ( wave.TakeData()->samples[1], -7 );

	// other chunks, of an odd size too
	CHECK( Load(
		Chunk( "RIFF",
			WaveHeader() + Chunk( "LIST", "odd" ) + Chunk( "data", samples ) ),
		wave ) );
	CHECK_EQ( wave.GetNumSamples(), 2 );

	// says that it is longer than the file
	CHECK( Load(
		Chunk( "RIFF", WaveHeader() + "data" + Little<int>( -1 ) + samples ),
		wave ) );
	CHECK_EQ( wave.GetNumSamples(), 2 );

	// no sound in it
	CHECK( Load( Chunk( "RIFF", WaveHeader() + Chunk( "data", "" ) ), wave ) );
	CHECK_EQ( wave.GetNumSamples(), 0 );
	CHECK( !Load( "", wave ) );
	CHECK( !Load( "RIFF", wave ) );
	CHECK( !Load( Chunk( "RIFF", "WAVE" ), wave ) );
}

TEST( sound, waveCutOffAnywhere ) {
	const std::string file =
		Chunk( "RIFF", WaveHeader() + Chunk( "data", std::string( 64, 'x' ) ) );

	for ( size_t size = 0; size < file.size(); size++ ) {
		idWaveFile wave;
		if ( Load( file.substr( 0, size ), wave ) ) {
			CHECK( wave.GetNumSamples() < 32 );
		}
	}
}

/*
================
idTestWorld

A sound world without a place, that is mixed when the test says so
================
*/
class idTestWorld {
public:
	idTestWorld() {
		world.Init( nullptr );
		emitter = world.AllocLocalSoundEmitter();
	}

	// a decl that nobody wrote plays the file of its name
	void Start( const char *sound, int flags = 0 ) {
		const idSoundShader *shader = declManager->FindSound( sound );

		emitter->StartSound( shader, SCHANNEL_ANY, 0.0f, flags | SSF_GLOBAL );
		time = soundSystemLocal.GetCurrent44kHzTime() + MIXBUFFER_SAMPLES;
	}

	// mixes the next block and returns the loudest sample
	float Mix() {
		alignas( 16 ) float mix[MIXBUFFER_SAMPLES * 2] = {};

		world.MixLoop( time, 2, mix );
		time += MIXBUFFER_SAMPLES;

		float loudest = 0.0f;
		for ( const float sample : mix ) {
			loudest = Max( loudest, idMath::Fabs( sample ) );
		}
		return loudest;
	}

	const idSoundSample *Sample() const {
		return emitter->channels[0].leadinSample;
	}

	idSoundWorldLocal    world;
	idSoundEmitterLocal *emitter;
	int                  time = 0;
};

TEST( sound, missingFileBeeps ) {
	idTestWorld test;

	test.Start( "sound/test/nothing" );
	CHECK( test.Sample()->defaultSound );
	CHECK( test.Mix() > 100.0f );

	// lights don't flicker with it
	CHECK_EQ( test.world.FindAmplitude(
				  test.emitter, test.time, nullptr, SCHANNEL_ANY, false ),
		0.0f );
}

TEST( sound, purgedWhileItPlays ) {
	for ( const char *name :
		{ "sound/test/tone.ogg", "sound/test/beep.wav" } ) {
		idTestWorld test;

		test.Start( name, SSF_LOOPING );
		CHECK( !test.Sample()->defaultSound );
		CHECK( test.Mix() > 100.0f );

		idSoundSample *sample = soundSystemLocal.soundCache->FindSound( name );
		sample->PurgeSoundSample();
		CHECK( test.Mix() > 100.0f );

		// and the next one loads it again
		sample->Reload( true );
		CHECK( !sample->purged );
		CHECK( test.Mix() > 100.0f );
	}
}

TEST( sound, loopOfNothing ) {
	const std::string empty =
		Chunk( "RIFF", WaveHeader() + Chunk( "data", "" ) );
	fileSystem->WriteFile( "sound/test/empty.wav", empty.data(), empty.size() );

	idTestWorld test;
	test.Start( "sound/test/empty", SSF_LOOPING );
	CHECK_EQ( test.Mix(), 0.0f );
}

TEST( sound, slowMotion ) {
	idTestWorld test;

	test.world.SetSlowmo( true );
	soundSystem->SetPlayingSoundWorld( &test.world );
	for ( const float speed : { 1.0f, 0.5f, 0.25f, 0.0f, 100.0f } ) {
		test.world.SetSlowmoSpeed( speed );
		test.Start( "sound/test/tone.ogg", SSF_LOOPING );
		test.Start( "sound/test/beep.wav", SSF_LOOPING );
		test.Mix();
		CHECK( test.Mix() < 200000.0f );
	}
}

TEST( sound, effectsGoOnInTheNextBlock ) {
	const int NUM_SAMPLES = 1000;

	idRandom           random;
	std::vector<float> whole( NUM_SAMPLES );
	for ( float &sample : whole ) {
		sample = random.CRandomFloat() * 1000.0f;
	}
	std::vector<float> parts = whole;

	const auto process = []( enviroSuitFX_t &fx, float *samples, int count ) {
		fx.lowpass.SetParms( 2000.0f, 2.0f );
		fx.lowpass.Process( samples, count );
		fx.combs[0].Process( samples, count, 300, 0.333f );
	};

	enviroSuitFX_t fx;
	process( fx, whole.data(), NUM_SAMPLES );

	fx = {};
	process( fx, parts.data(), 7 );
	process( fx, parts.data() + 7, NUM_SAMPLES - 7 );
	CHECK( whole == parts );

	// the cvars can be anything
	for ( const int delay : { 0, -5, 1 << 30, 3 } ) {
		fx.combs[1].Process( parts.data(), NUM_SAMPLES, delay, 0.333f );
	}
}
